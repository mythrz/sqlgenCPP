/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>

#include <AzCore/IO/FileIO.h>
#include <AzFramework/IO/LocalFileIO.h>
#include <Clients/sqlgenCPPSystemComponent.h>
#include <sqlgenCPP/sqlgenCPPBus.h>

#include "SaveFacade.h"

#if defined(MINIMAL_CONSUMER_HAS_SQLITE) && MINIMAL_CONSUMER_HAS_SQLITE
#include <sqlite3.h>
#endif

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <string>

#if !defined(_WIN32)
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace MyGame
{
    bool SaveAndReloadProfileRoundTrip(const Persistence::PlayerSaveProfile& profile);
} // namespace MyGame

namespace
{
    struct ScopedTempDir
    {
        std::filesystem::path dir;

        explicit ScopedTempDir(const char* prefix)
        {
            static std::atomic<uint64_t> counter{ 0 };
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            const std::string name = std::string(prefix) + "_" + std::to_string(stamp) + "_" + std::to_string(counter.fetch_add(1));
            dir = std::filesystem::temp_directory_path() / name;
            std::error_code ec;
            std::filesystem::create_directories(dir, ec);
        }

        ~ScopedTempDir()
        {
            std::error_code ec;
            std::filesystem::remove_all(dir, ec);
        }
    };

    struct ScopedLocalFileIO
    {
        AZ::IO::FileIOBase* previous = nullptr;
        AZ::IO::LocalFileIO localFileIO;

        explicit ScopedLocalFileIO(const char* userAliasPath)
        {
            previous = AZ::IO::FileIOBase::GetInstance();
            AZ::IO::FileIOBase::SetInstance(nullptr);
            AZ::IO::FileIOBase::SetInstance(&localFileIO);
            if (userAliasPath != nullptr)
            {
                localFileIO.SetAlias("@user@", userAliasPath);
            }
        }

        ~ScopedLocalFileIO()
        {
            AZ::IO::FileIOBase::SetInstance(nullptr);
            if (previous != nullptr)
            {
                AZ::IO::FileIOBase::SetInstance(previous);
            }
        }
    };

#if !defined(_WIN32)
    struct ScopedChmod
    {
        std::filesystem::path path;
        mode_t restoreMode = 0644;

        ScopedChmod(std::filesystem::path p, mode_t newMode, mode_t restore = 0644)
            : path(std::move(p))
            , restoreMode(restore)
        {
            ::chmod(path.c_str(), newMode);
        }

        ~ScopedChmod()
        {
            ::chmod(path.c_str(), restoreMode);
        }
    };
#endif

#if defined(MINIMAL_CONSUMER_ORM_ENABLED) && MINIMAL_CONSUMER_ORM_ENABLED && defined(MINIMAL_CONSUMER_HAS_SQLITE) && MINIMAL_CONSUMER_HAS_SQLITE
    std::string QuerySingleText(sqlite3* db, const char* sql)
    {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
        {
            return {};
        }
        std::string out;
        if (sqlite3_step(stmt) == SQLITE_ROW)
        {
            if (const auto* txt = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0)))
            {
                out = txt;
            }
        }
        sqlite3_finalize(stmt);
        return out;
    }

    int QuerySingleInt(sqlite3* db, const char* sql)
    {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
        {
            return -1;
        }
        int out = -1;
        if (sqlite3_step(stmt) == SQLITE_ROW)
        {
            out = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
        return out;
    }

    std::string ToLower(std::string s)
    {
        std::ranges::transform(s, s.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return s;
    }
#endif

#if !(defined(MINIMAL_CONSUMER_ORM_ENABLED) && MINIMAL_CONSUMER_ORM_ENABLED)

    TEST(MinimalGameConsumerTest, OffMode_ReportsExplicitOffAndStubsFailWithoutCreatingFiles)
    {
        ScopedTempDir tempRoot("o3de_minconsumer_off");
        ScopedLocalFileIO fileIO(tempRoot.dir.string().c_str());
        sqlgenCPP::sqlgenCPPSystemComponent component;

        auto* requests = sqlgenCPP::sqlgenCPPInterface::Get();
        ASSERT_NE(requests, nullptr);
        EXPECT_FALSE(requests->IsCodeFirstOrmEnabled());
        const auto selection = requests->GetBackendSelection();
        EXPECT_FALSE(selection.ormEnabled);
        EXPECT_EQ(selection.requestedMode, sqlgenCPP::BackendMode::Off);
        EXPECT_EQ(selection.reason, sqlgenCPP::BackendSelectionReason::ExplicitOff);
        EXPECT_FALSE(MyGame::Persistence::IsOrmBackendAvailable());

        const MyGame::Persistence::PlayerSaveProfile profile{ 1, "OffMode", 3, 50 };
        EXPECT_FALSE(MyGame::SaveAndReloadProfileRoundTrip(profile));

        const auto dbPath = tempRoot.dir / "Database" / "Saves" / "stub.db";
        const auto saveRes = MyGame::Persistence::SavePlayerProfile(dbPath.string(), profile);
        EXPECT_FALSE(saveRes.ok);
        EXPECT_FALSE(std::filesystem::exists(dbPath));

        const auto loadRes = MyGame::Persistence::LoadPlayerProfile(dbPath.string(), 1);
        EXPECT_FALSE(loadRes.ok);
        EXPECT_FALSE(loadRes.profile.has_value());
        EXPECT_FALSE(std::filesystem::exists(dbPath));
    }

#else

    TEST(MinimalGameConsumerTest, RequiredMode_RoundTripAndIndependentLoadVerifyAllFields)
    {
        ScopedTempDir tempRoot("o3de_minconsumer_rt");
        ScopedLocalFileIO fileIO(tempRoot.dir.string().c_str());
        sqlgenCPP::sqlgenCPPSystemComponent component;

        auto* requests = sqlgenCPP::sqlgenCPPInterface::Get();
        ASSERT_NE(requests, nullptr);
        EXPECT_TRUE(requests->IsCodeFirstOrmEnabled());
        EXPECT_EQ(requests->GetBackendSelection().reason, sqlgenCPP::BackendSelectionReason::Enabled);
        EXPECT_TRUE(MyGame::Persistence::IsOrmBackendAvailable());

        const MyGame::Persistence::PlayerSaveProfile expected{ 7, "Aria", 19, 42500 };
        EXPECT_TRUE(MyGame::SaveAndReloadProfileRoundTrip(expected));

        const auto dbPath = tempRoot.dir / "Database" / "Saves" / "profile.db";
        ASSERT_TRUE(std::filesystem::exists(dbPath));

        const auto loaded = MyGame::Persistence::LoadPlayerProfile(dbPath.string(), 7);
        ASSERT_TRUE(loaded.ok) << loaded.error;
        ASSERT_TRUE(loaded.profile.has_value());
        EXPECT_EQ(loaded.profile->slotId, expected.slotId);
        EXPECT_EQ(loaded.profile->playerName, expected.playerName);
        EXPECT_EQ(loaded.profile->level, expected.level);
        EXPECT_EQ(loaded.profile->gold, expected.gold);

        // Missing slot in a valid save returns success + std::nullopt
        const auto missingSlot = MyGame::Persistence::LoadPlayerProfile(dbPath.string(), 999);
        EXPECT_TRUE(missingSlot.ok) << missingSlot.error;
        EXPECT_FALSE(missingSlot.profile.has_value());
    }

    TEST(MinimalGameConsumerTest, RequiredMode_MissingFileReturnsNulloptWithoutCreatingFile)
    {
        ScopedTempDir tempRoot("o3de_minconsumer_missing");
        const auto missingPath = tempRoot.dir / "does_not_exist.db";

        const auto loaded = MyGame::Persistence::LoadPlayerProfile(missingPath.string(), 1);
        EXPECT_TRUE(loaded.ok) << loaded.error;
        EXPECT_FALSE(loaded.profile.has_value());
        EXPECT_FALSE(std::filesystem::exists(missingPath));
    }

#if defined(MINIMAL_CONSUMER_HAS_SQLITE) && MINIMAL_CONSUMER_HAS_SQLITE
    TEST(MinimalGameConsumerTest, RequiredMode_UnrelatedDeleteJournalDbIsNotMutated)
    {
        ScopedTempDir tempRoot("o3de_minconsumer_unrelated");
        const auto unrelatedPath = tempRoot.dir / "unrelated.db";

        sqlite3* db = nullptr;
        ASSERT_EQ(sqlite3_open_v2(unrelatedPath.c_str(), &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr), SQLITE_OK);
        ASSERT_EQ(sqlite3_exec(db, "PRAGMA journal_mode=DELETE; PRAGMA user_version=7; CREATE TABLE Sentinel(k INTEGER PRIMARY KEY, v TEXT); INSERT INTO Sentinel VALUES(42, 'keep');", nullptr, nullptr, nullptr), SQLITE_OK);
        sqlite3_close(db);

        const auto loaded = MyGame::Persistence::LoadPlayerProfile(unrelatedPath.string(), 1);
        EXPECT_FALSE(loaded.ok);
        EXPECT_FALSE(loaded.profile.has_value());

        sqlite3* verifyDb = nullptr;
        ASSERT_EQ(sqlite3_open_v2(unrelatedPath.c_str(), &verifyDb, SQLITE_OPEN_READONLY, nullptr), SQLITE_OK);
        EXPECT_EQ(ToLower(QuerySingleText(verifyDb, "PRAGMA journal_mode;")), "delete");
        EXPECT_EQ(QuerySingleInt(verifyDb, "PRAGMA user_version;"), 7);
        EXPECT_EQ(QuerySingleInt(verifyDb, "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name='PlayerSaves';"), 0);
        EXPECT_EQ(QuerySingleText(verifyDb, "SELECT v FROM Sentinel WHERE k=42;"), "keep");
        sqlite3_close(verifyDb);
    }

    TEST(MinimalGameConsumerTest, RequiredMode_ValidWalSavePreservesWalOnReadOnlyLoad)
    {
        ScopedTempDir tempRoot("o3de_minconsumer_wal");
        const auto savePath = tempRoot.dir / "wal_save.db";

        const MyGame::Persistence::PlayerSaveProfile expected{ 3, "Vega", 12, 900 };
        const auto saved = MyGame::Persistence::SavePlayerProfile(savePath.string(), expected);
        ASSERT_TRUE(saved.ok) << saved.error;

        const auto loaded = MyGame::Persistence::LoadPlayerProfile(savePath.string(), 3);
        ASSERT_TRUE(loaded.ok) << loaded.error;
        ASSERT_TRUE(loaded.profile.has_value());
        EXPECT_EQ(loaded.profile->playerName, "Vega");

        sqlite3* verifyDb = nullptr;
        ASSERT_EQ(sqlite3_open_v2(savePath.c_str(), &verifyDb, SQLITE_OPEN_READONLY, nullptr), SQLITE_OK);
        EXPECT_EQ(ToLower(QuerySingleText(verifyDb, "PRAGMA journal_mode;")), "wal");
        sqlite3_close(verifyDb);
    }
#endif

#if !defined(_WIN32)
    TEST(MinimalGameConsumerTest, RequiredMode_PermissionsReadOnlySucceedsAndUnreadableFails)
    {
        ScopedTempDir tempRoot("o3de_minconsumer_perms");
        const auto savePath = tempRoot.dir / "perm_save.db";

        const MyGame::Persistence::PlayerSaveProfile expected{ 5, "Nova", 8, 1234 };
        const auto saved = MyGame::Persistence::SavePlayerProfile(savePath.string(), expected);
        ASSERT_TRUE(saved.ok) << saved.error;

        // Read-only file (0444): LoadPlayerProfile must still succeed
        {
            ScopedChmod roGuard(savePath, 0444, 0644);
            const auto loaded = MyGame::Persistence::LoadPlayerProfile(savePath.string(), 5);
            ASSERT_TRUE(loaded.ok) << loaded.error;
            ASSERT_TRUE(loaded.profile.has_value());
            EXPECT_EQ(loaded.profile->playerName, "Nova");
        }

        // Unreadable file (0000) when non-root: LoadPlayerProfile must fail cleanly
        if (::geteuid() != 0)
        {
            ScopedChmod noReadGuard(savePath, 0000, 0644);
            const auto loaded = MyGame::Persistence::LoadPlayerProfile(savePath.string(), 5);
            EXPECT_FALSE(loaded.ok);
            EXPECT_FALSE(loaded.profile.has_value());
        }
    }
#endif

#endif // MINIMAL_CONSUMER_ORM_ENABLED
} // namespace

AZ_UNIT_TEST_HOOK(DEFAULT_UNIT_TEST_ENV);
