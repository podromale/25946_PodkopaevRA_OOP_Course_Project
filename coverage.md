# Test coverage

All 16 CTest cases passed on Windows using ClangCL and LLVM. The report covers the five files below. It excludes the application entry point, tests and third-party code.

Each cell shows the number executed, the total and the percentage. A dash means LLVM found no branches.

| File | Lines | Functions | Branches | Regions |
|---|---:|---:|---:|---:|
| [core/model.cpp](core/model.cpp) | 206/206 (100.00%) | 58/58 (100.00%) | 89/98 (90.82%) | 189/189 (100.00%) |
| [app/sqlite_store.cpp](app/sqlite_store.cpp) | 200/210 (95.24%) | 18/18 (100.00%) | 43/48 (89.58%) | 72/77 (93.51%) |
| [app/sqlite_store.h](app/sqlite_store.h) | 9/9 (100.00%) | 1/1 (100.00%) | — | 1/1 (100.00%) |
| [app/window.cpp](app/window.cpp) | 238/242 (98.35%) | 16/18 (88.89%) | 44/50 (88.00%) | 150/160 (93.75%) |
| [app/forms.cpp](app/forms.cpp) | 398/427 (93.21%) | 22/23 (95.65%) | 61/90 (67.78%) | 181/218 (83.03%) |
| **Total** | 1051/1094 (96.07%) | 115/118 (97.46%) | 237/286 (82.87%) | 593/645 (91.94%) |
