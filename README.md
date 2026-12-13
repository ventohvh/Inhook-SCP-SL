# INHOOK — Internal DLL

Внутреннее меню SCP: Secret Laboratory для Windows x64 / DirectX 11.
Меню рисуется через DX11 игры и получает ввод из её окна. Сборка выпускает один файл: **`dist/Inhook-Internal.dll`**.

## Сборка LLVM-MinGW

Нужны Windows x64, PowerShell и распакованный [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw/releases).
Проверенная версия — `20261202`, вариант `ucrt-x86_64`. Python не требуется.

```powershell
git clone https://github.com/ventohvh/Inhook-SCP-SL.git
cd Inhook-SCP-SL
powershell -NoProfile -ExecutionPolicy Bypass -File .\internal\Build-Portable.ps1 -Clean -ToolchainBin "C:\Tools\llvm-mingw\bin"
```

Замени путь к компилятору на свой. В папке `bin` должны быть `x86_64-w64-mingw32-clang.exe`, `x86_64-w64-mingw32-clang++.exe` и `llvm-windres.exe`.
Вместо аргумента можно задать переменную окружения `LLVM_MINGW_BIN`.

`-Clean` очищает предыдущий переносимый кэш и выходную папку перед сборкой. Для повторной сборки с использованием кэша опусти этот параметр.

## Сборка Visual Studio 2022

Установи Visual Studio 2022 или Build Tools с **Desktop development with C++**, Windows SDK и CMake 3.24 или новее:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\internal\Build.ps1
```

Оба варианта кладут готовую DLL в `dist/`. Объектные файлы и кэш остаются отдельно в `.build/portable/` или `.build/msvc/`.
Вариант LLVM-MinGW проверен локальной сборкой; для Visual Studio нужна соответствующая установленная среда.

## Запуск и управление

После загрузки DLL модуль устанавливает DX11-перехваты и создаёт меню на swap chain игры. Отдельное окно приложения или EXE-просмотрщик не создаётся. Загрузчик DLL в репозиторий не входит.

Шрифты, иконки и модели встроены в DLL: папку `assets/` рядом с готовым файлом размещать не нужно. Она требуется только для пересборки.

- **Insert / Delete** — открыть или закрыть меню.
- **End** — остановить оверлей и вернуть ввод; DLL остаётся в процессе до завершения игры.
- **Pause** — panic key по умолчанию.
- Остальные бинды меняются в меню; игровые действия требуют включения соответствующих переключателей.
- Конфиги сохраняются в `%LOCALAPPDATA%\InhookInternal\`.
- Модель Chaos в ESP-превью вращается при удержании ПКМ и движении мыши.

## Разделы меню

| Раздел | Содержимое |
| --- | --- |
| Players | ESP, скелеты, роли, HP при наличии данных, список игроков и спектаторов, чамсы и ESP-превью |
| World | Предметы и изображения, фильтры, навигация, свет и визуальные эффекты |
| Aim / Weapon | pSilent, FOV, выбор кости, проверки целей, triggerbot и управление отдачей |
| Main | Bunnyhop, freecam, third person, локальная модель и noclip с проверкой игровых разрешений |
| Configs | Именованные профили и сохранение настроек |

## Исходники

| Путь | Назначение |
| --- | --- |
| `internal/src/` | DLL, DX11 runtime, игровые данные и функции |
| `internal/gui/` | Меню, виджеты, анимации, бинды и конфиги |
| `internal/assets/` | Встраиваемые ресурсы |
| `internal/imgui/` | Dear ImGui и DX11/Win32 backends |
| `internal/hooks/minhook/` | MinHook |
| `internal/Build-Portable.ps1` | Сборка LLVM-MinGW |
| `internal/Build.ps1`, `internal/CMakeLists.txt` | Сборка Visual Studio / CMake |
| `docs/ARCHITECTURE.md` | Карта компонентов и потоков |

Отдельный EXE-просмотрщик, его исходники, тестовые экспорты и имитация ввода удалены. В выходной папке находится только DLL; кэш, логи и локальные архивы в Git не входят.

## Версия игры и ограничения

Игровые поля и адреса привязаны к `GameAssembly.dll` с SHA-256:

```text
4fb771399fcb2211365eeeaeea0efd4d22761e679901cb2b96d37251b49effba
```

При несовпадении хеша сбор игровых данных отключается. После обновления игры требуется обновить профиль и проверить ABI.

Сборка не подтверждает работоспособность каждой функции на сервере. Регистрация попаданий pSilent отдельно не подтверждена. Во время использования зафиксирована ошибка **SL-AC Violation**; обход античита в проект не входит.

Лицензии и происхождение сторонних ресурсов: [THIRD_PARTY.md](THIRD_PARTY.md).
