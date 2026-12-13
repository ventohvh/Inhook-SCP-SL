# INHOOK — SCP: Secret Laboratory

Исходники внутреннего C++-модуля для Windows x64 / DirectX 11 и отдельного просмотрщика меню. В репозитории нет Python-оверлея, скриптов анализа, компилятора, дампов памяти и готовых DLL/EXE. Python для сборки не нужен.

## Сборка

Сначала скачай проект через Git или **Code → Download ZIP**:

```powershell
git clone https://github.com/ventohvh/Inhook-SCP-SL.git
cd Inhook-SCP-SL
```

### Вариант 1: LLVM-MinGW

Нужны Windows x64, PowerShell и распакованный [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw/releases). Использованная при проверке версия — `20261202`, архив `ucrt-x86_64`. Компилятор в репозиторий не включён.

Из корня проекта выполни, заменив путь на свой:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\internal\Build-Portable.ps1 -ToolchainBin "C:\Tools\llvm-mingw\bin"
```

В указанной папке должны находиться `x86_64-w64-mingw32-clang.exe`, `x86_64-w64-mingw32-clang++.exe` и `llvm-windres.exe`. Вместо аргумента можно задать переменную окружения `LLVM_MINGW_BIN`.

Результат:

```text
internal/build-portable/Inhook-Internal.dll
internal/build-portable/MenuPreview.exe
```

Повторная сборка использует готовые объектные файлы. После изменения заголовков и `.inc` они пересобираются. Шрифты, иконки и модели автоматически встраиваются в DLL из `internal/assets/`.

### Вариант 2: Visual Studio 2022

Установи Visual Studio 2022 или Build Tools с компонентами **Desktop development with C++**, Windows SDK и CMake 3.24 или новее. Затем:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\internal\Build.ps1
```

Результат находится в `internal/build-x64/Release/`: `Inhook-Internal.dll` и `MenuPreview.exe`. Поддерживается только x64. В текущей редакции проверен путь LLVM-MinGW; путь Visual Studio требует соответствующей установленной среды.

## Что запускать

`MenuPreview.exe` открывает меню в отдельном DX11-окне, без игры. Рядом с ним должна лежать DLL из той же сборки. Здесь можно проверить вкладки, конфиги, бинды и ESP-превью Chaos. Реальных игроков и предметов в просмотрщике нет.

`Inhook-Internal.dll` — сам внутренний модуль, а не самостоятельное приложение. В репозитории нет инжектора. Интерфейс ручной интеграции описан в [`internal/src/Api.h`](internal/src/Api.h); префикс экспортов `Soufiw_` сохранён для совместимости с просмотрщиком.

## Настройки и управление

| Клавиша по умолчанию | Действие |
| --- | --- |
| Insert / Delete | Открыть или закрыть меню |
| End | Остановить внутренний оверлей; DLL остаётся в процессе |
| Pause | Panic key |
| ПКМ | Удержание Aim при включённой функции |
| F5 / F6 | Бинды Third person / Freecam |
| Space | Бинд Bunnyhop |

Игровые действия требуют включения соответствующего переключателя. Клавиши и режимы меняются в **Players → Keybinds** и соответствующих разделах. Для вращения модели в ESP-превью удерживай ПКМ и двигай мышь.

Конфиги сохраняются в `%LOCALAPPDATA%\InhookInternal\`. Именованные профили находятся во вкладке **Configs**, общие параметры — в окне настроек. Файлы текущего пользователя не входят в репозиторий.

## Что находится в проекте

- **Players:** боксы, скелеты, ник, роль, дистанция, HP при наличии данных, список игроков и спектаторов, цвета, чамсы и ESP-превью модели Chaos.
- **World:** предметы и их изображения, фильтры, навигационные метки, настройки света и визуальных эффектов.
- **Aim / Weapon:** pSilent, FOV, выбор кости, дистанция, проверка видимости и противников, triggerbot и управление отдачей.
- **Main:** bunnyhop, freecam, third person, локальная модель и noclip, который зависит от разрешений игры.
- **Интерфейс:** темы, масштаб, бинды, конфиги, watermark IH и плавные переходы.

Это перечень реализованных компонентов, а не подтверждение работы каждого из них на любом сервере. pSilent изменяет данные выстрела; серверная регистрация попаданий отдельно не подтверждена. В превью используется игровая модель Chaos и отдельная процедурная idle-анимация с интерполяцией, а не оригинальный игровой animation clip.

## Проверки

Из корня проекта после переносимой сборки:

```powershell
.\internal\build-portable\MenuPreview.exe --self-test .\internal\build-portable\self-test.log
.\internal\build-portable\MenuPreview.exe --hook-test .\internal\build-portable\hook-test.log
.\internal\build-portable\MenuPreview.exe --capture .\internal\build-portable\menu.png --page 3
```

Для Visual Studio замени `build-portable` на `build-x64\Release`. Проверяй код завершения программы и строки `FAIL` / `FAILED` в отчёте. Самопроверки изолируют свои конфиги от пользовательских.

Проверки охватывают интерфейс, сохранение настроек, бинды, DX11-состояние, resize, обработку ввода, математику направлений и данные превью. Они не проверяют серверные попадания и совместимость с SL-AC. Во время использования была зафиксирована ошибка **SL-AC Violation**; обход античита в проект не входит.

## Привязка к версии игры

Игровые поля и адреса привязаны к `GameAssembly.dll` с SHA-256:

```text
4fb771399fcb2211365eeeaeea0efd4d22761e679901cb2b96d37251b49effba
```

При несовпадении хеша модуль отключает получение игровых данных. После обновления игры требуется обновить профиль и проверить ABI; отключение проверки хеша не заменяет обновление адресов.

## Структура и зависимости

| Путь | Назначение |
| --- | --- |
| `internal/src/` | DLL, DX11 runtime, игровые данные и функции, C++-самопроверки |
| `internal/gui/` | Страницы меню, виджеты, анимации, бинды и конфиги |
| `internal/assets/` | Встраиваемые шрифты, изображения и модели |
| `internal/imgui/` | Dear ImGui и DX11/Win32 backends |
| `internal/hooks/minhook/` | MinHook |
| `internal/Build-Portable.ps1` | Сборка LLVM-MinGW без Python и CMake |
| `internal/Build.ps1`, `internal/CMakeLists.txt` | Сборка Visual Studio / CMake |
| `docs/ARCHITECTURE.md` | Карта компонентов и потоков |

Лицензии и происхождение сторонних ресурсов: [`THIRD_PARTY.md`](THIRD_PARTY.md). Папки сборок, локальные инструменты, архивы, логи и дампы исключены через `.gitignore`.
