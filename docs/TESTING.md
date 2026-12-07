# Тестирование графического интерфейса

Откройте в VS Code корневую папку `Proektnay_deytelnost` с файлами `CMakeLists.txt` и `CMakePresets.json`. Установите расширение **CMake Tools** (`ms-vscode.cmake-tools`). Для сборки нужны CMake 3.22+, Ninja, компилятор C++17 и совместимый с ним комплект Qt 6 с модулями Widgets, Network и Test. Вход в аккаунт VS Code для запуска тестов не нужен.

В Windows добавьте в `PATH` каталоги с CMake, Ninja, компилятором и DLL Qt. В `CMAKE_PREFIX_PATH` укажите каталог комплекта Qt, внутри которого находится `lib/cmake/Qt6`. Для Qt MinGW нужен соответствующий MinGW, с Qt для MSVC используйте окружение Visual Studio Developer Shell. Если задали переменные в терминале, откройте из него редактор командой `code .`. Для индивидуальных путей можно создать игнорируемый Git файл `CMakeUserPresets.json` и унаследовать нужный пресет. Пример для собственной установки MinGW:

```powershell
$qt = 'D:/Qt/6.12.0/mingw_64'
$qtTools = 'D:/Qt/Tools'
$env:Path = "$qtTools/CMake_64/bin;$qtTools/Ninja;$qtTools/mingw1310_64/bin;$qt/bin;$env:Path"
$env:CMAKE_PREFIX_PATH = $qt
$env:CXX = 'g++'
code .
```

## Выбор набора

1. В палитре команд (`Ctrl+Shift+P`) выберите **CMake: Select Configure Preset**.
2. Выберите **GUI с заглушками** (`gui-unit`) для независимой проверки окна. Появится группа `GuiUnit`. Для неё нужны Qt и заголовки общих контрактов. Из ядра компилируется только тип данных `Board`.
3. Выберите **Testing** (`testing`) для общей сборки. Появятся `GuiUnit`, `GuiIntegration`, `NetworkGuiIntegration` и группы других модулей, доступные в текущей ветке. Для этого пресета нужны рабочие реализации ядра, сессии, ботов и сетевых адаптеров, а также Git и доступ к GoogleTest и nlohmann/json при первой настройке.
4. Выполните **CMake: Configure** и **CMake: Build**. Если скачивание зависимостей блокирует сеть, укажите в локальном пресете `FETCHCONTENT_SOURCE_DIR_GOOGLETEST` и `FETCHCONTENT_SOURCE_DIR_JSON`. Значения должны указывать на корни распакованных исходников GoogleTest 1.14.0 и nlohmann/json 3.11.3.
5. Откройте **Testing** (колба слева). Нажмите ▶ сверху для всех доступных тестов, ▶ у группы для всей группы или ▶ у строки для одного теста. Наборы данных одного сценария Qt Test показываются одной строкой. Красный результат можно раскрыть в **Test Results**, где показывается вывод проверки.

Если колба скрыта, включите **Testing** в меню вертикальной панели или через **View: Show Testing**. Если тестов нет, проверьте, что CMake Tools включён, открыта корневая папка и сборка завершилась успешно. Нажмите **Refresh Tests**. Сообщения конфигурации и компиляции находятся в панели **Output**, канал **CMake/Build**. После правок в C++ выполните **CMake: Build**, особенно если добавили или переименовали тесты.

Для диагностики из терминала используйте `cmake --preset gui-unit`, `cmake --build --preset gui-unit` и `ctest --preset gui-unit`. С пресетом `testing` те же команды собирают и проверяют весь доступный проект. Для отбора проверок через CTest предусмотрены метки `gui-unit` и `gui-integration`. Для пользовательской сборки задайте `BUILD_TESTING=OFF` и оставьте `TICTACTOE_GUI_ONLY=OFF`.

## Что подменяется

В `tests/gui_session/stubs/scriptedbackend.h` заглушки реализуют границу между окном и сессией. Они записывают параметры вызовов и передают события, выбранные тестом. Например, тест сообщает окну, что соперник отключился, и проверяет текст, состояние поля и кнопок. Заглушка каталога возвращает заданный список комнат. Окно, игровое поле, сетевые диалоги, обработчики кликов и запись настроек работают из `gui/`. Для записи настроек в тестах используются временные каталоги.

`GuiIntegration` и `NetworkGuiIntegration` связывают те же классы GUI с реальными модулями и проверяют локальную игру, сохранения и сетевое взаимодействие. Сетевые тесты используют локальные сокеты и UDP-обнаружение. Если проверка LAN падает, проверьте брандмауэр и освободите порт обнаружения, закрыв другие копии игры. Проверку между двумя компьютерами проводят отдельно.

## Сценарии GUI

| Группа | Сценарий | Что проверяет |
|---|---|---|
| GuiUnit | `menuAndSizeValidation` | Начальное состояние меню, неверные размеры, параметры игры 4×4 |
| GuiUnit | `botSettingsAndScriptedTurn` | Выбор сложности и стороны, блокировка на ходу бота и отображение его ответа |
| GuiUnit | `mouseKeyboardAndRejectedMove` | Координаты мыши и клавиатуры, занятая клетка, сообщение об отклонённом ходе |
| GuiUnit | `failedLocalCreation` | Сообщение и блокировка поля при отказе создать сессию |
| GuiUnit | `victoryAndDraw` | Отображение победы и ничьей, блокировка ходов |
| GuiUnit | `undoRestartAndSave` | Передача команд отмены и перезапуска, обновление сохранения при откате |
| GuiUnit | `restoresSettingsAndRejectsBadSave` | Передача ходов для восстановления, отображение настроек и повреждённого сохранения |
| GuiUnit | `hostSettingsAndListeningError` | Параметры создания комнаты, сообщение при отказе и ожидание соперника |
| GuiUnit | `joinAndConnectionEvents` | Адрес и порт, ошибки подключения, отключение, возобновление и прерывание |
| GuiUnit | `lanCatalogSelection` | Запрос поиска, скрытие закрытой комнаты, выбор адреса и порта |
| GuiUnit | `networkConsentAndMalformedBoard` | Ответы на запросы соперника, блокировка при недопустимом поле |
| GuiIntegration | `sizeBoundariesAndWinLength` | Границы 3–20 и длина линии для 3, 4, 5, 6 и 20 |
| GuiIntegration | `arrowKeysEnterAndSpaceChangeBoard` | Перемещение стрелками и ход по Enter и пробелу |
| GuiIntegration | `continueRestoresLocalBoardTurnAndUndo` | Восстановление поля, очереди и истории для отмены |
| GuiIntegration | `restoresBotModeAndDifficulty` | Восстановление режима с ботом и уровня |
| GuiIntegration | `rejectsCorruptLocalHistory` | Отказ при недействительной последовательности ходов |
| GuiIntegration | `botSideRoundTrip` | X/O, все три сложности, отмена, перезапуск, сохранение и продолжение |
| GuiIntegration | `continuesWhenSavedTurnBelongsToBot` | Возобновление хода настоящего бота после восстановления |
| GuiIntegration | `migratesVersionOneBotSaveOnFourByFour` | Продолжение сохранения старого формата на поле 4×4 |
| GuiIntegration | `singleSizeStartsSessionAndClickMakesMove` | Ввод размера и ход мышью в настоящей сессии |
| GuiIntegration | `botModeUpdatesBoardFromSession` | Отображение хода настоящего бота |
| GuiIntegration | `undoAndRestartButtonsUpdateBoard` | Работу кнопок отмены и перезапуска с живой сессией |
| GuiIntegration | `winnerFromTeamRulesIsDisplayed` | Реакцию окна на четвёртый знак при правилах 4×4 |
| GuiIntegration | `drawFromTeamRulesIsDisplayed` | Реакцию окна на ничью |
| GuiIntegration | `networkMoveAndRemoteReplyReachGui` | Отображение обоих ходов при обмене по TCP |
| GuiIntegration | `networkRefusalIsDisplayed` | Ошибку подключения и возможность повторной попытки |
| NetworkGuiIntegration | `joinsGameFoundThroughLanCatalog` | Обнаружение комнаты, поиск по имени и подключение |
| NetworkGuiIntegration | `choosesSideAndPlaysWithAgreedUndoAndRestart` | Выбор стороны и согласованные отмену и перезапуск |
| NetworkGuiIntegration | `cannotJoinGameAlreadyHostedInSameWindow` | Защиту от подключения к собственной комнате |
| NetworkGuiIntegration | `showsCountdownAndAutomaticallyResumesAfterSocketLoss` | Отсчёт и восстановление окна после разрыва TCP |
| NetworkGuiIntegration | `disablesRestartAfterDisconnectAtEndOfGame` | Запрет перезапуска после ухода соперника с сохранением результата |
| NetworkGuiIntegration | `fourByFourNetworkGameEndsOnlyOnFourthMark` | Завершение сетевой партии 4×4 на четвёртом знаке |
| NetworkGuiIntegration | `reportsWelcomeTimeout` | Сообщение о тайм-ауте подключения |
| NetworkGuiIntegration | `hostRejectsConnectionWithoutHelloAndCanStillPlay` | Отказ несостоявшемуся подключению и готовность принять следующего игрока |
