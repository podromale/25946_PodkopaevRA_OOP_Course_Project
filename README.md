# Vehicle Maintenance Register

A C++17 desktop application for recording vehicle owners, vehicles, service plans, completed work, and consumables. The interface uses Qt Widgets and displays Russian labels. Qt SQL stores data in a local SQLite database.

## Use the application

1. Add an owner and a vehicle. An owner can have more than one vehicle.
2. Select a vehicle and plan service by date, odometer reading, or both. The plan becomes due as soon as either threshold is reached. Edit the vehicle to update its current odometer reading.
3. Complete the selected plan by entering the actual date and adding labor and consumables. You can also record a completed service without a plan.
4. Open the **History** tab to see the original thresholds, completion date, line items, and total.

## Database

The default database is `service.sqlite3` in the user's application data directory. On Windows this is normally `%LOCALAPPDATA%\AutoService\service.sqlite3`.

The database has four tables. Foreign keys link `vehicles` to `owners`, `service_records` to `vehicles`, and `service_items` to `service_records`. The item table distinguishes labor and consumables and preserves their display order. Prices are stored as integer kopecks.

Each edit loads the records, applies the change and rewrites all four tables in one transaction. This keeps the code simple for a small local database. If an edit or write fails, SQLite rolls it back and the window keeps the previous state.

## Build and run

Install CMake 3.21 or later, a C++17 compiler, and Qt 6.5 or later with Widgets, Sql, and the QSQLITE driver. Select the Qt kit that matches your compiler and architecture. CMake can download GoogleTest with Git if a compatible installation is unavailable.

Windows PowerShell example with MSVC x64 and Qt 6.8.3. Replace the Qt path with your installation path.

```powershell
$qt = "C:/Qt/6.8.3/msvc2022_64"
$env:Path = "$qt/bin;$env:Path"
cmake -S . -B build -A x64 "-DCMAKE_PREFIX_PATH=$qt"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\build\Release\auto_service.exe
```

To run from File Explorer, deploy the Qt runtime, platform plugin and SQLite driver alongside the executable.

```powershell
& "$qt/bin/windeployqt.exe" --release --no-translations --include-plugins qsqlite .\build\Release\auto_service.exe
```

Single-configuration generators place the executable directly in the build directory. Use `-DBUILD_TESTING=OFF` for an application-only build.

## Project layout and design

| Directory | Contents |
|---|---|
| [core/](core/) | Owners, vehicles, service records and cost calculations |
| [app/](app/) | Main window, data entry dialogs, and SQLite storage |
| [tests/](tests/) | GoogleTest cases for the core and Qt Widgets workflows |

![The Qt interface, service logic, SQLite storage and database file](assets/architecture.png)

When you save a form, the service logic checks the data and the storage layer writes it to SQLite. The window refreshes after the save succeeds.

- **Encapsulation.** Classes keep their data private and validate it at construction or when it changes. For example, a completed service must contain a valid date and at least one line item.
- **Abstraction, inheritance, and polymorphism.** The abstract `ServiceItem` defines the common interface. `WorkItem` and `ConsumableItem` override `cost()` for fixed-price labor and quantity-based materials. The service total calls this method through the base type.
- **Composition and RAII.** A `ServiceRecord` owns its line items through `std::unique_ptr<ServiceItem>`. Owners, vehicles, and their service history are linked by identifiers inside the registry.
- **Factory Method.** `ItemCreator::append` calls the virtual `create` method. The form and SQLite loader use both concrete creators to reconstruct labor and consumables.
- **IDs and validation.** IDs start at 1 and records stay in insertion order, so the record with ID 3 is at index 2. A loop checks that no other vehicle has the same plate. The two `ServiceRecord` constructors represent a new plan and a completed service entered directly into history.

## Tests and coverage

All 16 tests passed. They covered 96.07% of the measured lines. [View coverage by file](coverage.md).

GoogleTest and CTest run tests for model validation, service deadlines and costs, and the factory method. Temporary SQLite databases exercise saving and reopening records, and rollback and retry after a failed write. The Qt offscreen cases exercise the application window.

To measure the domain model, SQLite storage, and Qt window on Windows, install the Visual Studio Clang tools and put `llvm-profdata` and `llvm-cov` on `PATH`. Use the same Qt kit as the normal build. The commands print the coverage summary.

```powershell
$coverageBuild = "build/coverage"
cmake -S . -B $coverageBuild -A x64 -T ClangCL -DENABLE_COVERAGE=ON "-DCMAKE_PREFIX_PATH=$qt"
cmake --build $coverageBuild --config Release --target core_tests gui_tests
$profiles = (New-Item -ItemType Directory "$coverageBuild/profiles-$([guid]::NewGuid())").FullName
$env:LLVM_PROFILE_FILE = "$profiles/%m-%p.profraw"
ctest --test-dir $coverageBuild -C Release --no-tests=error --output-on-failure
llvm-profdata merge -sparse $profiles -o "$coverageBuild/coverage.profdata"
$sources = @("core/model.cpp", "app/sqlite_store.cpp", "app/sqlite_store.h", "app/window.cpp", "app/forms.cpp")
$objects = @("$coverageBuild/Release/core_tests.exe", "-object", "$coverageBuild/Release/gui_tests.exe")
llvm-cov report @objects "-instr-profile=$coverageBuild/coverage.profdata" --sources $sources
Remove-Item Env:LLVM_PROFILE_FILE
```

## Doxygen

Open [the Doxygen reference](docs/html/index.html) in a browser from your local copy of the project.
Run `doxygen Doxyfile` from the project folder to regenerate the pages after editing the header comments.
