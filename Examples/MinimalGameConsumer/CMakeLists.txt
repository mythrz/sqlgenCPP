# Runnable minimal game consumer demonstrating Pattern B (optional/two-mode):
# builds with Gem::sqlgenCPP.ORM when enabled (REQUIRED/AUTO) or falls back to
# the C++20 stub when SQLGENCPP_ORM_MODE=OFF.

if(TARGET Gem::sqlgenCPP.ORM)
    ly_add_target(
        NAME MyGame.SaveStore STATIC
        NAMESPACE Gem
        SCAN_FOR_MODULES
        CXX_STANDARD 26
        FILES_CMAKE
            mygame_savestore_orm_files.cmake
        TARGET_PROPERTIES
            O3DE_PRIVATE_TARGET TRUE
        INCLUDE_DIRECTORIES
            PUBLIC
                .
        BUILD_DEPENDENCIES
            PRIVATE
                Gem::sqlgenCPP.ORM
    )
    target_compile_options(MyGame.SaveStore
        PRIVATE
            $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Wshadow>
    )
    set(_mygame_orm_enabled 1)
else()
    ly_add_target(
        NAME MyGame.SaveStore STATIC
        NAMESPACE Gem
        FILES_CMAKE
            mygame_savestore_stub_files.cmake
        TARGET_PROPERTIES
            O3DE_PRIVATE_TARGET TRUE
        INCLUDE_DIRECTORIES
            PUBLIC
                .
    )
    set(_mygame_orm_enabled 0)
endif()

if(PAL_TRAIT_BUILD_TESTS_SUPPORTED AND PAL_TRAIT_SQLGENCPP_TEST_SUPPORTED)
    set(_mygame_test_extra_deps "")
    set(_mygame_has_sqlite 0)
    if(TARGET 3rdParty::sqlite)
        list(APPEND _mygame_test_extra_deps 3rdParty::sqlite)
        set(_mygame_has_sqlite 1)
    endif()

    ly_add_target(
        NAME MinimalGameConsumer.Tests ${PAL_TRAIT_TEST_TARGET_TYPE}
        NAMESPACE Gem
        FILES_CMAKE
            consumer_tests_files.cmake
        COMPILE_DEFINITIONS
            PRIVATE
                MINIMAL_CONSUMER_ORM_ENABLED=${_mygame_orm_enabled}
                MINIMAL_CONSUMER_HAS_SQLITE=${_mygame_has_sqlite}
        INCLUDE_DIRECTORIES
            PRIVATE
                .
                "${CMAKE_CURRENT_LIST_DIR}/../../Code/Source"
        BUILD_DEPENDENCIES
            PRIVATE
                AZ::AzTest
                AZ::AzFramework
                Gem::sqlgenCPP.API
                Gem::sqlgenCPP.Private.Object
                Gem::MyGame.SaveStore
                ${_mygame_test_extra_deps}
    )
    unset(_mygame_test_extra_deps)
    unset(_mygame_has_sqlite)

    ly_add_googletest(
        NAME Gem::MinimalGameConsumer.Tests
    )
endif()
unset(_mygame_orm_enabled)
