# Крестики-нолики

Настольная игра на C++17 и Qt 6. В комплекте исходников находятся модули
core, session, session/qt и gui. Автоматические тесты находятся в tests.
Технические материалы команды находятся в docs.

## Тестирование в VS Code

[Инструкция для команды](docs/TESTING.md)

## Сборка и тестирование в Windows

Установите CMake 3.22 или новее, Ninja, Qt 6 с модулями Widgets, Network
и Test, совместимый компилятор C++17 и Git. Контрольная конфигурация
использует CMake 3.30.5, Qt 6.12.0 MinGW x64 и GCC 13.1.0.
Qt и компилятор должны относиться к совместимому комплекту.

В PowerShell из каталога исходников укажите корень установленной Qt.
Пример структуры каталогов подходит для Qt Online Installer.
Если инструменты установлены отдельно, задайте их фактические пути.

    $qtRoot = 'D:/Qt'
    $qt = Join-Path $qtRoot '6.12.0/mingw_64'
    $compiler = Join-Path $qtRoot 'Tools/mingw1310_64/bin/g++.exe'
    $ninja = Join-Path $qtRoot 'Tools/Ninja/ninja.exe'
    $env:Path = "$(Split-Path $compiler);$qt/bin;$env:Path"
    cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$qt" "-DCMAKE_CXX_COMPILER=$compiler" "-DCMAKE_MAKE_PROGRAM=$ninja"
    cmake --build build/release --parallel
    ctest --test-dir build/release --output-on-failure
    & './build/release/app.exe'

CMake загружает GoogleTest 1.14.0 и nlohmann/json 3.11.3. Для автономной
первой конфигурации дополните команду параметрами
`-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=путь` и `-DFETCHCONTENT_SOURCE_DIR_JSON=путь`.
Указывайте корни распакованных исходников соответствующих версий.
Для сборки только приложения добавьте -DBUILD_TESTING=OFF, тогда
GoogleTest и Qt Test не потребуются.

Для проверки конкретной группы используйте
ctest --test-dir build/release -L gui --output-on-failure.
Обычный запуск CTest выполняет тесты заново. Исходники и тесты собираются
одной конфигурацией. Панель Testing и CTest показывают результат каждого сценария GUI. Тест инфраструктуры
помечен ярлыком infrastructure.

Для пользовательской поставки скопируйте app.exe в новый каталог под именем
TicTacToe.exe и запустите windeployqt из того же комплекта Qt.

    & "$qt/bin/windeployqt.exe" --release --no-translations --compiler-runtime './package/TicTacToe.exe'

Сохраните DLL и подкаталоги, созданные windeployqt. Исполняемые файлы
тестов остаются в каталоге сборки.

## Материалы команды

- [Сетевой протокол](docs/PROTOCOL.md)
- [Устройство сессии](docs/SESSION_ARCHITECTURE.md)
- [Связь GUI и сессии](docs/GUI_INTEGRATION.md)
