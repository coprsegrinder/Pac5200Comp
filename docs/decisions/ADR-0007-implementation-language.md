# ADR-0007: Implementation language and standard

- **Status:** Proposed with Step 37 (accepted when the user approves the step); open to revision.
- **Context:** The core of ADR-0006 must be readable, deterministic, checkable at compile time for layout and table sizes, buildable on this machine without new downloads, and usable later inside a native Windows 11 executable.
- **Facts (probe, `tools/architecture.py --probe`, F-307):** g++ 14.2.0 and clang 19.1.1 (WinLibs) with CMake 3.30.4 and Ninja are installed; no `cl`, no Rust or Go; .NET has runtimes (3.1, 8.0, 10.0) but **no SDK**; Java 15 and Python 3.14 are present.
- **Decision:**
  1. **C++17**, in a restricted subset for the core: structs, namespaces, `constexpr`, `static_assert`, `enum class`, fixed-width integers; **no** exceptions, RTTI, heap allocation, virtual functions, standard streams or floating point in the core. The platform layer may use the full language and the Windows API.
  2. **Warnings are errors:** `-std=c++17 -Wall -Wextra -Werror -pedantic` with both compilers; later `-fno-exceptions -fno-rtti` for the core.
  3. **Layout rule:** state structs are plain (standard-layout) structs with named padding; no anonymous struct inside a union (clang rejects it with `-pedantic`, F-308); byte views by `memcpy`.
  4. **Build:** CMake with Ninja (Stage 73). Python 3.14 stays the language of the analysis tools and the test oracle.
- **Alternatives:** C11 (workable, less readable and no `constexpr` layout checks), Rust (not installed, needs a download and approval), C# (no SDK installed), Java (heavier packaging), Python (too slow for the product). See the table in `docs/architecture.md` section 4.
- **Consequences:** No tool has to be downloaded for Phase VIII. The Windows front end (Phase XI) will choose its own libraries; the core's API is plain C++ structs, so any front end can call it.
- **Verification:** the probe compiled and ran a RAM-image test with `static_assert` and `constexpr` under both compilers (T-239).
