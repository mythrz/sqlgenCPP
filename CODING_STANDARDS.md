# Coding Standards — `sqlgenCPP`

> **Standards-Version:** `1.0.0`
> **Applies To:** `sqlgenCPP` (public O3DE gem) and its `CodeFirstCppDB` integration.

---

## 1. Toolchain, Language Standard & Feature Gating

* **C++20 O3DE Shell (`Private.Object`, `.API`, `.Editor`, `.Tests`):** Follows O3DE's native C++20 baseline (`CMAKE_CXX_STANDARD=20`, `-fno-exceptions`, `CXX_SCAN_FOR_MODULES OFF`) so the gem remains forward-ready for O3DE's planned C++23 baseline update (`o3de/o3de#19971`).
* **C++26 ORM / Reflection Layer (`CodeFirstCppDB_Core`, `CodeFirstCppDB_DAL`, `Gem::sqlgenCPP.ORM`, `Gem::sqlgenCPP.TestImpl`):**
  * Requires GNU GCC `>= 16.1` with C++26 (`cxx_std_26`), `.ixx` module interface units, `CXX_SCAN_FOR_MODULES ON`, `CXX_MODULE_STD ON`, and `import std;`.
  * **Graceful Public Gating (`SQLGENCPP_ORM_MODE`):** Preserve `AUTO` (default), `REQUIRED`, and `OFF` modes (exposing `SQLGENCPP_ORM_ENABLED`) so downstream consumers on older compilers can still build the O3DE gem shell cleanly when `AUTO` or `OFF` is selected.

## 2. Shared `std` BMI & Multi-Config Contracts

* **BMI Flag Consistency:** Keep BMI-affecting compile options (`-fexceptions`, `-freflection`, `-ffp-contract=off`, and per-config contract flags) aligned across all C++26 module targets so CMake + Ninja Multi-Config (`debug;profile;release`) share a single `std` BMI per build configuration.
* **Multi-Config Contracts (`SQLGENCPP_CONTRACTS_MODE` / `CODEFIRST_ENABLE_CONTRACTS`):**
  * Supports `OFF` (default for standalone public builds), `ON`, and `DEBUG_PROFILE` (default when `O3DE::Cpp26ModuleFlags` is present).
  * `Debug`/`Profile` (when enabled) use `-fcontracts` and link `stdc++exp`.
  * `Release` (and `OFF`) use `-fcontract-evaluation-semantic=ignore` with zero `stdc++exp` link dependency.
* **No BMI-Splitting `PUBLIC` Defines:** Keep test-only macros (such as `CODEFIRST_CONTRACTS_ENFORCED`) `PRIVATE` on test targets rather than `PUBLIC` on `CodeFirstCppDB_Core`.

## 3. File Layout, Naming & Formatting

* **Flat Gem Layout:** Standard O3DE gem root (`CMakeLists.txt`, `gem.json`, `Code/`, `Assets/`, `Examples/`, `Registry/`, `README.md`, `THIRD_PARTY_NOTICES.md`, `CODING_STANDARDS.md`).
* **Module Units:** Use `.ixx` for C++26 module interface units under the `codefirst.*` namespace.
* **Headers:** Every `.h` header must start with `#pragma once` on line 1 for `CMAKE_UNITY_BUILD=ON` compatibility.
* **Warnings:** Prefer `-Wall -Wextra -Wpedantic -Wshadow` as `PRIVATE` compile options on C++26 module/bridge/test-impl targets (`-Werror` OFF).
* **CMake Hygiene:** Guard test targets with `if(PAL_TRAIT_BUILD_TESTS_SUPPORTED)` and omit unused `AUTOMOC` on `.Editor` targets without `Q_OBJECT` classes.

## 4. Architectural Boundaries & Exception Firewall

* **Shell vs. Module Isolation:** Keep all `<AzCore/...>` and `AZStd::*` types strictly inside the C++20 O3DE shell (`sqlgenCPP.Private.Object`, `.API`, `.Editor`, `.Tests`).
* **C++20-Clean Bridge / TestImpl Boundary:** Any public bridge or test-entry header included by C++20 O3DE code must contain zero `import` statements and zero `<AzCore/...>` includes, and every entry point must be `noexcept` with a `try { ... } catch (...)` firewall translating C++26 exceptions into structured error codes before returning to `-fno-exceptions` O3DE code.
* **C++23 Forward Readiness:** Audit implicit-move `return` expressions and range-based `for` temporary lifetimes in public C++20 headers.

## 5. Testing & Verification

* **Standalone Submodule Tests:** `CodeFirstCppDB` must configure, build, and pass `ctest` standalone outside O3DE across `CODEFIRST_ENABLE_CONTRACTS={OFF,ON,DEBUG_PROFILE}`.
* **O3DE Integration Tests:** `Gem::sqlgenCPP.Tests` + `Gem::sqlgenCPP.TestImpl` must pass via `AzTestRunner` / `ctest`, and `sqlgenCPP` must configure cleanly under `SQLGENCPP_ORM_MODE={AUTO,REQUIRED,OFF}`.

## 6. Licensing & Public Repository Hygiene

* **Permitted Licenses Only:** Only commercially usable open-source dependencies with verified licenses (MIT, Apache-2.0, BSD, ISC, Zlib, BSL-1.0, Unlicense, CC0-1.0, Public Domain) may be integrated. Retain all upstream `LICENSE` files and keep `THIRD_PARTY_NOTICES.md` up to date.
* **Public Hygiene:** Never commit local filesystem paths, private workspace or project names, internal review notes, or unpatched vulnerability reports.
