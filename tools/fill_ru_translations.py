#!/usr/bin/env python3
"""Заполняет русские переводы в resources/i18n/spotty_ru.ts.

Порядок работы с переводами:

    cmake --build build --target update_translations   # lupdate соберёт строки из кода
    python3 tools/fill_ru_translations.py              # проставит known-переводы
    cmake --build build                                # lrelease соберёт .qm в ресурсы

Скрипт трогает только пустые и помеченные `unfinished` переводы, поэтому правки,
внесённые вручную или в Qt Linguist, он не затирает.

С `--force` перезаписываются и готовые переводы — это нужно, когда формулировку в
словаре исправили: без ключа правка осталась бы только в скрипте и до интерфейса не
дошла.

Строки, которых нет в словаре, остаются непереведёнными и печатаются в конце — это
единственный способ заметить, что в интерфейсе появился новый текст.
"""

import re
import sys
from pathlib import Path

TS_FILE = Path(__file__).resolve().parent.parent / "resources" / "i18n" / "spotty_ru.ts"

#: Переводы по исходной строке. Ключи — ровно то, что стоит в tr() в коде.
TRANSLATIONS = {
    "Show array elements": "Показывать элементы массивов",
    "When disabled, object arrays are combined into one branch showing the last values. "
    "Changing this setting clears the tree.":
        "Если выключено, объекты массива объединяются в одну ветку с последними значениями "
        "полей. Изменение этой настройки очищает дерево.",
    "Mark field absent after": "Считать поле отсутствующим через",
    "Fields are dimmed after this time without updates. The hide and remove buttons use "
    "the same limit.":
        "Если поле не обновляется это время, оно приглушается. Кнопки скрытия и удаления "
        "используют тот же срок.",
    "Field update unit": "Единица периодичности полей",
    "Hertz (Hz)": "Герцы (Гц)",
    "Milliseconds (ms)": "Миллисекунды (мс)",
    "Rate (Hz)": "Частота (Гц)",
    "Period (ms)": "Период (мс)",
    "Scan": "Скан",
    "Scan duration": "Время сканирования",
    "Scan network once": "Однократно сканировать сеть",
    "Double-click or right-click to rename": "Двойной щелчок или правая кнопка мыши для изменения имени",
    "Show node numbers in hexadecimal": "Показывать номера нод в шестнадцатеричном формате",
    "Only the selected node: disable broadcast discovery": "Только выбранная нода: отключить широковещательный поиск",
    "Disconnect adapter": "Отключить адаптер",
    "Connect adapter": "Подключить адаптер",
    "Clear names": "Стереть имена",
    "Rename": "Переименовать",
    "Right-click to rename": "Правая кнопка мыши для изменения имени",
    "Rebooting": "Перезагрузка",
    "Network nodes": "Сетевые ноды",
    "Nodes": "Ноды",
    "Common history": "Общая история",
    "Show all output instead of the selected node's history":
        "Показывать общий вывод вместо истории выбранной ноды",
    "No network adapters available": "Нет доступных сетевых адаптеров",
    "Clear list": "Очистить список",
    "№": "№",
    "Double-click to rename": "Двойной щелчок для изменения имени",
    "Online": "В сети",
    "No response": "Нет ответа",
    # --- Общие элементы интерфейса ---
    "&File": "&Файл",
    "&View": "&Вид",
    "&Help": "&Справка",
    "&Interface": "&Интерфейс",
    "&Quit": "В&ыход",
    "&Settings...": "&Настройки...",
    "&About Spotty": "&О программе",
    "About Spotty": "О программе",
    "&Theme": "&Тема",
    "&Dark": "&Тёмная",
    "&Light": "&Светлая",
    "Dark": "Тёмная",
    "Light": "Светлая",
    "System": "Системный",
    "Settings": "Настройки",
    "Settings - %1": "Настройки — %1",
    "General": "Общие",
    "Terminal": "Терминал",
    "Send": "Отправка",
    "Logging": "Логирование",
    "Data": "Данные",
    "Interfaces": "Интерфейсы",
    "Shortcuts": "Горячие клавиши",
    "Language": "Язык",
    "Theme": "Тема",
    "Interface": "Интерфейс",
    "Device": "Устройство",
    "Name": "Имя",
    "Alias": "Псевдоним",
    "Format": "Формат",
    "Termination": "Терминация",
    "Shortcut": "Сочетание клавиш",
    "Pattern": "Выражение",
    "Colour": "Цвет",
    "Directory": "Каталог",
    "File name": "Имя файла",
    "Length": "Длина",
    "Preview": "Предпросмотр",
    "Start": "Пуск",
    "Stop": "Стоп",
    "Copy": "Копировать",
    "Select All": "Выделить всё",
    "Undo": "Отменить",
    "Redo": "Повторить",
    "Cut": "Вырезать",
    "Paste": "Вставить",
    "Browse...": "Обзор...",
    "Repeat": "Повтор",
    "Mode": "Режим",
    "None": "Нет",
    "Text": "Текст",
    "Hex": "Hex",
    "Base64": "Base64",

    # --- Строка интерфейса и состояния ---
    "Not selected": "Не выбрано",
    "Open": "Открыт",
    "Opening": "Открывается",
    "Closed": "Закрыт",
    "Unavailable": "Недоступен",
    "Error": "Ошибка",
    "unavailable": "недоступен",
    "Open the interface": "Открыть интерфейс",
    "Close the interface": "Закрыть интерфейс",
    "Interface settings": "Настройки интерфейса",
    "Address": "Адрес",
    "VID:PID": "VID:PID",
    "Hide from the interface list": "Скрыть из списка интерфейсов",
    "&Open / Close": "&Открыть / закрыть",
    "Open / close interface": "Открыть или закрыть интерфейс",
    "Toggle &DTR": "Переключить &DTR",
    "Toggle &RTS": "Переключить &RTS",
    "Send &Break": "Послать &BREAK",
    "Control lines": "Линии управления",
    "Control lines: uppercase means asserted":
        "Линии управления: заглавные — линия поднята",
    "RX %1  TX %2": "Принято %1  Отправлено %2",
    # --- Сервер потока (streamserver) ---
    "Stream server": "Сервер потока",
    "Stream server: %1": "Сервер потока: %1",
    "Transport": "Способ",
    "Socket": "Сокет",
    "Path": "Путь",
    "TCP": "TCP",
    "Listen on": "Слушать на",
    "This computer only": "Только этот компьютер",
    "All interfaces (remote access)": "Все интерфейсы (удалённый доступ)",
    "Pass on sent data": "Передавать отправленное",
    "Start when Spotty starts": "Запускать вместе со Spotty",
    "No authentication: the port is open to everyone on the network.":
        "Авторизации нет: порт открыт для всех в сети.",
    "Stopped.": "Остановлен.",
    "Cannot start: %1": "Не удалось запустить: %1",
    "Listening on %1.": "Слушает на %1.",
    "Connect to: %1.": "Подключаться к: %1.",
    "Clients: %1 · to clients %2 · from clients %3":
        "Клиентов: %1 · клиентам %2 · от клиентов %3",
    "Dropped %1: the interface is not open.": "Отброшено %1: интерфейс не открыт.",
    "all interfaces": "все интерфейсы",
    "Enter the socket path.": "Введите путь сокета.",
    "%1 is already used by another program.": "%1 уже занят другой программой.",
    "A client was disconnected: it does not read the stream fast enough.":
        "Клиент отключён: он не успевает читать поток.",
    # --- Перехват порта (uartproxy) ---
    "\"%1\" is not a valid name in /dev.": "\"%1\" не годится как имя в /dev.",
    "%1 - in port lists (administrator rights, once per boot)":
        "%1 — виден в списках портов (права администратора, раз за загрузку)",
    "%1 - no rights, enter the path by hand":
        "%1 — без прав, путь вводится вручную",
    "%1 does not exist.": "%1 не существует.",
    "%1 is already used by something else: choose another name.":
        "%1 уже занято чем-то другим: выберите другое имя.",
    "%1 was not created by Spotty and is left untouched.":
        "%1 создан не Spotty, поэтому его не трогаем.",
    "%1 was not created.": "%1 не создан.",
    "Administrator rights are needed to remove %1.":
        "Чтобы удалить %1, нужны права администратора.",
    "Could not run %1.": "Не удалось запустить %1.",
    "Directory %1 does not exist.": "Каталога %1 не существует.",
    "No name: the other program has to open the path of the port itself, shown after "
    "opening. It changes on every run.":
        "Имени нет: другой программе придётся открывать путь самого порта, он показывается "
        "после открытия и меняется при каждом запуске.",
    "Only a name in /dev needs removing: other links disappear when the interface closes.":
        "Удалять нужно только имя в /dev: остальные ссылки исчезают при закрытии интерфейса.",
    "%1 - enter this path in the other program": "%1 — этот путь нужно ввести в другой программе",
    "The other program opens this port. macOS does not allow adding names to /dev, so the "
    "program must accept a typed path. The port's own path (/dev/ttysN) is shown in the "
    "interface state after opening: programs that list /dev/tty* show it themselves. Each "
    "side sets its own baud rate.":
        "Этот порт открывает другая программа. macOS не позволяет добавлять имена в /dev, "
        "поэтому программа должна принимать путь, набранный руками. Собственный путь порта "
        "(/dev/ttysN) показан в состоянии интерфейса после открытия: программы, которые "
        "перечисляют /dev/tty*, покажут его сами. Скорость каждая сторона выставляет свою.",
    "This system does not allow creating names in /dev, even with administrator rights. "
    "Use a path outside /dev, for example %1.":
        "Эта система не позволяет создавать имена в /dev, даже с правами администратора. "
        "Используйте путь вне /dev, например %1.",
    "macOS does not allow creating names in /dev.":
        "macOS не позволяет создавать имена в /dev.",
    "Ready: the other program opens %1.": "Готово: другая программа открывает %1.",
    "Spotty needs to create a virtual serial port name in /dev.":
        "Spotty нужно создать имя виртуального последовательного порта в /dev.",
    "The command failed.": "Команда завершилась с ошибкой.",
    "The link %1 is created when the interface opens. It does not appear in the port "
    "lists of other programs: enter the path.":
        "Ссылка %1 создаётся при открытии интерфейса. В списках портов других программ её "
        "нет: путь нужно ввести.",
    "The other program opens this port. Spotty creates a virtual port behind it. A name "
    "in /dev appears in the port lists of other programs; the link stays until the system "
    "restarts. Each side sets its own baud rate.":
        "Этот порт открывает другая программа, а за ним Spotty создаёт виртуальный порт. Имя "
        "в /dev попадает в списки портов других программ; ссылка остаётся до перезагрузки "
        "системы. Скорость каждая сторона выставляет свою.",
    "pkexec is not installed, so Spotty cannot ask for administrator rights. Choose a path "
    "outside /dev or create the link yourself.":
        "pkexec не установлен, и Spotty не может запросить права администратора. Выберите "
        "путь вне /dev или создайте ссылку сами.",
    "Serial proxy": "Перехват порта",
    "Real port": "Реальный порт",
    "Virtual port": "Виртуальный порт",
    "Port with the device": "Порт с устройством",
    "Spotty opens this port itself, so close it in the other program.":
        "Spotty открывает этот порт сам, поэтому в другой программе его нужно закрыть.",
    "Must match what the other program uses: a virtual port cannot report it.":
        "Должна совпадать с той, что использует другая программа: виртуальный порт её "
        "сообщить не может.",
    "Link path": "Путь ссылки",
    "Spotty creates a virtual port and puts a link with this fixed path to it: enter the "
    "path in the other program. Leave empty to use the port's own path, shown after opening "
    "- it changes on every run.":
        "Spotty создаёт виртуальный порт и кладёт на него ссылку с этим постоянным путём: "
        "введите его в другой программе. Если оставить пустым, используется собственный путь "
        "порта, он показывается после открытия и меняется при каждом запуске.",
    "Existing virtual port": "Готовый виртуальный порт",
    "Optional: use one end of a ready pair (for example made by socat) instead of creating "
    "a port.":
        "Необязательно: взять один конец готовой пары (например, созданной socat) вместо "
        "создания порта.",
    "Port for the other program": "Порт для другой программы",
    "The other program opens this port. If it does not exist, Spotty creates it with "
    "com0com together with a hidden partner port that Spotty uses itself. Each side sets its "
    "own baud rate.":
        "Этот порт открывает другая программа. Если его нет, Spotty создаёт его через com0com "
        "вместе со скрытым парным портом, который занимает сам. Скорость каждая сторона "
        "выставляет свою.",
    "State": "Состояние",
    "Checking...": "Проверка...",
    "Remove this virtual port": "Удалить этот виртуальный порт",
    "Open com0com setup...": "Открыть настройку com0com...",
    "com0com is not installed. Download: %1": "com0com не установлен. Скачать: %1",
    "Choose the name the other program will open.":
        "Выберите имя порта, который откроет другая программа.",
    "Ready: the other program opens %1, Spotty uses %2%3.":
        "Готово: другая программа открывает %1, Spotty занимает %2%3.",
    " (hidden)": " (скрытый)",
    "\"%1\" is not a valid port name.": "«%1» не годится в имя порта.",
    "%1 is already used by another device: choose another name.":
        "%1 уже занят другим устройством: выберите другое имя.",
    "%1 will be created when the interface opens (administrator rights will be requested).":
        "%1 будет создан при открытии интерфейса (Windows запросит права администратора).",
    "%1 - com0com, ready": "%1 — com0com, готов",
    "%1 - new": "%1 — новый",
    "There is no com0com port named %1.": "Порта com0com с именем %1 нет.",
    "The com0com setup program was not found. Install com0com from %1 and try again.":
        "Программа настройки com0com не найдена. Установите com0com с %1 и повторите.",
    "The com0com setup program was not found.": "Программа настройки com0com не найдена.",
    "The com0com program setupc.exe was not found.": "Программа com0com setupc.exe не найдена.",
    "com0com is not installed: Spotty needs it to create a virtual port.":
        "com0com не установлен, а без него Spotty не может создать виртуальный порт.",
    "%1 is already used by another device.": "%1 уже занят другим устройством.",
    "Administrator rights are needed to create %1.":
        "Чтобы создать %1, нужны права администратора.",
    "com0com did not create %1. Try the com0com setup.":
        "com0com не создал %1. Попробуйте через настройку com0com.",
    "Could not start %1: %2": "Не удалось запустить %1: %2",
    "Choose the real port with the device.": "Выберите реальный порт с устройством.",
    "Choose the virtual port that the other program will open.":
        "Выберите виртуальный порт, который откроет другая программа.",
    "Virtual port: %1": "Виртуальный порт: %1",
    "Virtual port %1: %2": "Виртуальный порт %1: %2",
    "Virtual port %1 disappeared.": "Виртуальный порт %1 пропал.",
    "Virtual port failed: %1": "Сбой виртуального порта: %1",
    "Cannot create a virtual port (%1).": "Не удалось создать виртуальный порт (%1).",
    "%1 already exists and is not a link.": "%1 уже существует и не является ссылкой.",
    "Cannot create %1: %2": "Не удалось создать %1: %2",
    "%1: %2": "%1: %2",
    "The program on the virtual port is not reading: its data is being dropped (capture "
    "is not affected).":
        "Программа на виртуальном порту не читает: её данные отбрасываются (на перехват это "
        "не влияет).",
    "Ln %1, Col %2": "Стр %1, Стлб %2",
    "Cursor position in the terminal: line number as in the line number column, "
    "column within the row":
        "Положение курсора в терминале: номер строки — как в колонке номеров, "
        "столбец — в пределах ряда",
    "%1/s": "%1/с",
    "  ·  %1": "  ·  %1",

    # --- Терминал ---
    "Show data as a hexadecimal dump": "Показать данные шестнадцатеричным дампом",
    "Show timestamps": "Показывать метки времени",
    "Show transmit and receive marks": "Показывать метки приёма и передачи",
    "Clear the terminal": "Очистить терминал",
    "Clear terminal": "Очистить терминал",
    "C&lear terminal": "О&чистить терминал",
    "Follow output": "Следовать за выводом",
    "Scroll to Bottom": "Прокрутить вниз",
    "&Hexadecimal dump": "&Шестнадцатеричный дамп",
    "&Timestamps": "&Метки времени",
    "Toggle hexadecimal dump": "Переключить шестнадцатеричный дамп",
    "Toggle timestamps": "Переключить метки времени",
    "Show time relative to the previous line":
        "Показывать время относительно предыдущей строки",
    "Timestamp format": "Формат метки времени",
    "Qt date/time format, for example HH:mm:ss.zzz":
        "Формат даты и времени Qt, например HH:mm:ss.zzz",
    "Font": "Шрифт",
    "Font size": "Размер шрифта",
    "Buffer size": "Размер буфера",
    "Bytes per hex row": "Байт в строке дампа",
    "Received text encoding": "Кодировка принимаемого текста",
    "Echo sent data into the terminal": "Отражать отправленное в терминале",
    "ANSI colours": "Цвета ANSI",
    "ANSI colour": "Цвет ANSI",
    "Reset to theme colours": "Вернуть цвета темы",
    "Colours will follow the theme again.": "Цвета снова будут следовать теме.",
    "Black": "Чёрный",
    "Red": "Красный",
    "Green": "Зелёный",
    "Yellow": "Жёлтый",
    "Blue": "Синий",
    "Magenta": "Пурпурный",
    "Cyan": "Голубой",
    "White": "Белый",
    "Bright black": "Яркий чёрный",
    "Bright red": "Яркий красный",
    "Bright green": "Яркий зелёный",
    "Bright yellow": "Яркий жёлтый",
    "Bright blue": "Яркий синий",
    "Bright magenta": "Яркий пурпурный",
    "Bright cyan": "Яркий голубой",
    "Bright white": "Яркий белый",

    # --- Строка отправки ---
    "Data to send": "Данные для отправки",
    "Open an interface to send data": "Откройте интерфейс, чтобы отправлять данные",
    "How the entered text is interpreted": "Как трактовать введённый текст",
    "Appended to every message": "Дописывается к каждой посылке",
    "Default format": "Формат по умолчанию",
    "Default termination": "Терминация по умолчанию",
    "History size": "Размер истории",
    "History is kept in a plain text file next to the configuration and survives restarts.":
        "История хранится текстовым файлом рядом с настройками и переживает перезапуск.",
    "Focus &send bar": "Фокус в &строку отправки",
    "Focus send bar": "Фокус в строку отправки",
    "Send to": "Отправить в",
    # Метка транспорта на кнопке скрытия: та же буква, что в колонке источника.
    "A": "A",
    "B": "B",
    "Hide output from interface %1. Its data is still parsed by panels, found by search "
    "and written to the log, and you can still send to it":
        "Скрыть вывод интерфейса %1. Его данные по-прежнему разбирают панели, находит "
        "поиск и пишет журнал, и отправлять в него можно как раньше",
    "Interface A": "Интерфейс A",
    "Interface B": "Интерфейс B",
    "Both": "Оба",
    "First available": "Первый доступный",
    "The interface is not open.": "Интерфейс не открыт.",
    "No interface selected.": "Интерфейс не выбран.",
    "Fill in the required settings to open this interface.":
        "Заполните обязательные настройки, чтобы открыть этот интерфейс.",

    # --- Подсказки на месте пустого вывода терминала ---
    "Choose an interface above to see its output here":
        "Выберите интерфейс наверху, чтобы увидеть здесь его вывод",
    "Interface is open — waiting for data": "Интерфейс открыт — ожидание данных",
    "Opening the interface…": "Открытие интерфейса…",
    "The interface could not be opened": "Интерфейс открыть не удалось",
    "This log file is empty": "Этот файл лога пуст",
    "No lines match the filter": "Ни одна строка не подходит под фильтр",

    # --- Кодирование данных ---
    "Not valid Base64.": "Некорректная запись Base64.",
    '"%1" is not a hexadecimal digit.': '«%1» не шестнадцатеричная цифра.',
    "Odd number of hexadecimal digits - one byte is two digits.":
        "Нечётное число шестнадцатеричных цифр — в байте их две.",

    # --- Макросы ---
    "Macros": "Макросы",
    "Command": "Команда",
    "Key": "Клавиша",
    "Send now": "Отправить",
    "Duplicate": "Дублировать",
    "Delete": "Удалить",
    "%1 · %2\nDouble-click to edit, right-click for options":
        "%1 · %2\nДвойной щелчок — правка, правая кнопка — действия",
    "Import macros": "Импорт макросов",
    "Export macros": "Экспорт макросов",
    "Import macros...": "Импортировать...",
    "Export macros...": "Экспортировать...",
    "Macro files (*.json)": "Файлы макросов (*.json)",
    "Could not read %1.": "Не удалось прочитать %1.",
    "Could not write %1.": "Не удалось записать %1.",
    "Exported to %1": "Экспортировано в %1",
    "There is nothing to export.": "Экспортировать нечего.",
    "Start repeating": "Начать повтор",
    "Stop repeating": "Остановить повтор",
    "Add macro": "Добавить макрос",
    "Edit macro": "Изменить макрос",
    "Delete macro": "Удалить макрос",
    "New macro": "Новый макрос",
    "New preset": "Новый набор",
    "Delete preset": "Удалить набор",
    'Delete preset "%1" and its file?': "Удалить набор «%1» вместе с файлом?",
    "Could not create a preset with that name.":
        "Не удалось создать набор с таким именем.",
    "Macro preset; each preset is a separate file":
        "Набор макросов; каждый набор — отдельный файл",
    "Shown on the macro list": "Показывается в списке макросов",
    'Macro "%1": %2': "Макрос «%1»: %2",
    "Macro shortcuts are assigned in the Macros panel, on each macro.":
        "Горячие клавиши макросов задаются в панели макросов, у каждого макроса.",
    "actual: %1 ms": "фактически: %1 мс",
    "Where the repeated macro goes": "Куда уходит повторяемый макрос",

    # --- Логирование ---
    # Коротко: подпись стоит в узкой боковой панели и в полном виде не помещается.
    # Подробное объяснение живёт во всплывающей подсказке.
    "Strip ANSI escape sequences": "Убирать коды ANSI",
    "Colour codes make the file hard to read outside a terminal and break searching through it.":
        "Цветовые коды мешают читать файл вне терминала и ломают поиск по нему.",
    "Include sent data": "Записывать отправленное",
    "Start recording": "Начать запись",
    "Stop recording": "Остановить запись",
    "Start / stop logging": "Начать или остановить запись",
    "Start / stop &recording": "Начать или остановить &запись",
    "Start recording when the interface opens":
        "Начинать запись при открытии интерфейса",
    "Recent logs": "Последние логи",
    "Use the context menu to view in the terminal. Drag out or press Ctrl+C to copy the file itself.":
        "Открывайте файл в терминале через контекстное меню. Перетаскивание или Ctrl+C "
        "копируют сам файл.",
    "Copy file": "Скопировать файл",
    "Delete selected": "Удалить выбранные",
    "Delete logs": "Удаление логов",
    "Could not delete: %1": "Не удалось удалить: %1",
    "Recording to %1": "Запись в %1",
    "Click to view in the terminal. Drag out or press Ctrl+C to copy the file itself.":
        "Щелчок открывает файл в терминале. Перетаскивание или Ctrl+C копируют сам файл.",
    "Select an interface before recording.": "Выберите интерфейс перед началом записи.",
    "Cannot create the log directory: %1": "Не удалось создать каталог логов: %1",
    "Cannot open the log file: %1": "Не удалось открыть файл лога: %1",
    "Log write failed: %1": "Ошибка записи лога: %1",
    "Log directory": "Каталог логов",
    "Placeholders: {alias}, {interface}, {date}, {time}":
        "Подстановки: {alias}, {interface}, {date}, {time}",
    "Viewing log: %1": "Просмотр лога: %1",
    "Back to live output": "К живому выводу",
    "Cannot open %1: %2": "Не удалось открыть %1: %2",
    "%1\n%2, %3": "%1\n%2, %3",

    # --- Поиск ---
    "Search": "Поиск",
    "Find in output": "Найти в выводе",
    "&Find...": "&Найти...",
    "Focus search": "Фокус в поле поиска",
    "Next match": "Следующее совпадение",
    "Previous match": "Предыдущее совпадение",
    "Regular expression": "Регулярное выражение",
    "Case sensitive": "Учитывать регистр",
    "For example: ^(WARN|ERROR).*[0-9]+$": "Например: ^(WARN|ERROR).*[0-9]+$",
    "Whole words": "Слова целиком",
    "Show only matching lines": "Только совпавшие строки",
    "Hides everything that does not match, instead of just highlighting it.":
        "Скрывает всё несовпавшее, а не просто подсвечивает совпадения.",
    "Highlight rules": "Правила подсветки",
    "Highlight colour": "Цвет подсветки",
    "Add rule": "Добавить правило",
    "Delete rule": "Удалить правило",
    "Add a highlight rule from the search pattern": "Добавить правило подсветки из образца поиска",
    "Double-click to change": "Двойной щелчок меняет цвет",

    # --- Генератор ---
    "Generator": "Генератор",
    "Packet counter": "Счётчик посылок",
    "Random bytes": "Случайные байты",
    "Fixed byte": "Постоянный байт",
    "Ramp 00..FF": "Пила 00..FF",
    "ASCII text": "Текст ASCII",
    "Byte value": "Значение байта",
    "Stream interval": "Период потока",
    "Send once": "Отправить один раз",
    "Stream": "Поток",
    "To send bar": "В строку отправки",
    "Put the generated data into the send bar without sending":
        "Положить порождённые данные в строку отправки, не отправляя",
    "Where the stream goes": "Куда уходит поток",

    # --- Пакетизация ---
    "Split incoming data by": "Разбивать принимаемое",
    "Stream (split on line breaks)": "Потоком (по переводам строк)",
    "Inter-byte timeout": "По межбайтовой паузе",
    "Delimiter": "По разделителю",
    "Fixed length": "По фиксированной длине",
    "Gap": "Пауза",
    "Maximum line length": "Максимальная длина строки",
    "Hexadecimal, for example 0A or 0D0A":
        "Шестнадцатеричная запись, например 0A или 0D0A",
    "Line breaks always end a line. The selected rule adds an earlier boundary: "
    "a delimiter, an inter-byte gap, or a maximum number of bytes.":
        "Перевод строки всегда завершает строку. Выбранное правило задаёт дополнительную "
        "границу: разделитель, межбайтовую паузу или предельное число байтов.",

    # --- Общие настройки ---
    "Takes effect after restarting Spotty.": "Вступит в силу после перезапуска Spotty.",
    "Open the remembered interface on startup":
        "Открывать запомненный интерфейс при запуске",
    "Opening a port asserts DTR, which resets many boards, and takes the port away "
    "from any other program using it.":
        "Открытие порта поднимает DTR, а у многих плат это сброс; порт при этом "
        "перехватывается у другой программы, которая им пользуется.",
    "Only one running copy of Spotty": "Только одна работающая копия Spotty",
    "Starting Spotty again raises the existing window instead of opening a second one.":
        "Повторный запуск покажет уже открытое окно вместо второго.",
    # --- Обновления ---
    'Preparing the update…': 'Подготовка обновления…',
    'Downloading the update…': 'Загрузка обновления…',
    'The update package has an invalid address.': 'Некорректный адрес пакета обновления.',
    'The update package is too large.': 'Пакет обновления слишком велик.',
    'The update checksum is not supported.': 'Контрольная сумма обновления не поддерживается.',
    'Could not save the downloaded package.': 'Не удалось сохранить скачанный пакет.',
    'The downloaded package failed verification.': 'Скачанный пакет не прошёл проверку.',
    'Update failed': 'Ошибка обновления',
    'Could not create a temporary directory for the update.': 'Не удалось создать временный каталог для обновления.',
    'The running application is not an installed macOS bundle.': 'Запущенное приложение не является установленным пакетом macOS.',
    'Automatic updates are available when Spotty is running as an AppImage.': 'Автоматическое обновление доступно при запуске Spotty из AppImage.',
    'No update package is available for this installation.': 'Для этой установки пакет обновления недоступен.',
    'Cannot update this location. Move Spotty to a writable location and try again.': 'Нет прав для обновления в этом каталоге. Переместите Spotty в доступный для записи каталог и повторите попытку.',
    'The update package does not contain a valid Spotty application.': 'Пакет обновления не содержит корректного приложения Spotty.',
    'Could not prepare the update package.': 'Не удалось подготовить пакет обновления.',
    'The update package does not contain Spotty.': 'Пакет обновления не содержит Spotty.',
    'Could not install the update. Check the application folder and the temporary directory.': 'Не удалось установить обновление. Проверьте каталог приложения и временный каталог.',
    'Could not start the update helper.': 'Не удалось запустить установщик обновления.',
    'Spotty will download and install the update, then restart.': 'Spotty скачает и установит обновление, а затем перезапустится.',
    'Update': 'Обновить',
    'Checks GitHub for updates when Spotty starts.': 'Проверять обновления на GitHub при запуске Spotty.',
    "What's new": "Что нового",
    "No release notes available.": "Описание изменений отсутствует.",
    'Version %1 is available. <a href="update">Update and restart</a> · <a href="notes">What\'s new</a>': 'Доступна версия %1. <a href="update">Обновить и перезапустить</a> · <a href="notes">Что нового</a>',
    "Updates": "Обновления",
    "Check for updates on startup": "Проверять обновления при запуске",
    "Asks GitHub for the latest release when Spotty starts. Nothing is downloaded or "
    "installed automatically.":
        "При запуске спрашивает у GitHub последний релиз. Ничего не скачивается и не "
        "устанавливается само.",
    "Check now": "Проверить сейчас",
    "Checking…": "Проверка…",
    "Version %1 is available. <a href=\"%2\">Download</a> · <a href=\"%3\">What's new</a>":
        "Доступна версия %1. <a href=\"%2\">Скачать</a> · <a href=\"%3\">Что нового</a>",
    "You have the latest version (%1).": "У вас последняя версия (%1).",
    "Could not check for updates: %1": "Не удалось проверить обновления: %1",
    "Update available": "Доступно обновление",
    "<b>Spotty %1 is available.</b><br>You have %2.":
        "<b>Вышел Spotty %1.</b><br>У вас %2.",
    "Download will start with %1.": "Будет загружен файл %1.",
    "The release page will open in your browser.": "Страница релиза откроется в браузере.",
    "You can turn update checks back on in Settings → General.":
        "Проверку обновлений можно вернуть в Настройки → Общие.",
    "Download": "Скачать",
    "Later": "Позже",
    "Don't check for updates": "Больше не проверять обновления",
    "Update checks are off. You can turn them back on in Settings.":
        "Проверка обновлений выключена. Вернуть её можно в настройках.",
    "No releases have been published yet.": "Релизов пока нет.",
    "Unexpected reply from the update server.": "Неожиданный ответ сервера обновлений.",
    "The latest release has no version number.": "У последнего релиза нет номера версии.",
    "The language, single-instance and enabled-plugin settings take effect after "
    "Spotty is restarted.":
        "Язык, режим единственного экземпляра и набор включённых плагинов вступят в силу "
        "после перезапуска Spotty.",
    "Reset": "Сброс",
    "Erases all settings, remembered interfaces and the send history. Cannot be undone.":
        "Стирает все настройки, запомненные интерфейсы и историю отправки. Действие "
        "необратимо.",
    "Reset everything to defaults…": "Сбросить всё к умолчаниям…",
    "Reset to defaults": "Сброс к умолчаниям",
    "This erases all settings, remembered interfaces and the send history, and cannot be "
    "undone.\n\nContinue?":
        "Это сотрёт все настройки, запомненные интерфейсы и историю отправки — действие "
        "необратимо.\n\nПродолжить?",
    "Settings, interfaces and history have been reset to defaults.":
        "Настройки, интерфейсы и история сброшены к умолчаниям.",
    "<b>Spotty %1</b><br>Modular terminal port monitor.<br><br>Author: %2<br><a "
    "href=\"%3\">%3</a><br><br>Configuration: %4":
        "<b>Spotty %1</b><br>Модульный терминал-монитор портов.<br><br>Автор: %2<br>"
        "<a href=\"%3\">%3</a><br><br>Настройки: %4",

    # --- UART ---
    "Serial / UART": "Последовательный порт / UART",
    "Port": "Порт",
    "Baud rate": "Скорость",
    "Data bits": "Бит данных",
    "Parity": "Чётность",
    "Stop bits": "Стоп-биты",
    "Flow control": "Управление потоком",
    "Even": "Чётная",
    "Odd": "Нечётная",
    "Mark": "Единица",
    "Space": "Ноль",
    "Hardware (RTS/CTS)": "Аппаратное (RTS/CTS)",
    "Software (XON/XOFF)": "Программное (XON/XOFF)",
    "Assert DTR on open": "Поднимать DTR при открытии",
    "Assert RTS on open": "Поднимать RTS при открытии",
    "On many boards DTR is wired to reset - clear it to avoid rebooting the device "
    "when the port opens.":
        "У многих плат DTR заведён на сброс — снимите флажок, чтобы открытие порта "
        "не перезагружало устройство.",
    "Invalid baud rate.": "Недопустимая скорость.",
    "The port does not support %1 baud.": "Порт не поддерживает скорость %1.",

    # --- Loopback ---
    "Loopback": "Петля",
    "Behaviour": "Поведение",
    "Echo what is sent": "Возвращать отправленное",
    "Emit generated data": "Выдавать порождённые данные",
    "Silent": "Молчать",
    "As the device implies": "По устройству",
    "loopback0 echoes what is sent, loopback1 emits generated lines.":
        "loopback0 возвращает отправленное, loopback1 выдаёт сгенерированные строки.",
    "Echo delay": "Задержка эха",
    "Simulates a device that takes time to answer.":
        "Изображает устройство, которому нужно время на ответ.",
    "Emit interval": "Период выдачи",
    "Include ANSI colour codes": "Добавлять цветовые коды ANSI",
    "Virtual channel": "Виртуальный канал",
    "Virtual echo channel": "Виртуальный канал-эхо",
    "Virtual data source": "Виртуальный источник данных",

    # --- J-Link RTT ---
    "J-Link RTT": "J-Link RTT",
    "J-Link": "J-Link",
    "RTT%1": "RTT%1",
    "Connection": "Подключение",
    "Target interface": "Целевой интерфейс",
    "SWD": "SWD",
    "JTAG": "JTAG",
    "Speed": "Скорость",
    "kHz": "кГц",
    "Target device": "Целевое устройство",
    "Exact SEGGER device name, e.g. \"NRF52832_XXAA\" — start typing to search. Required "
    "to connect.":
        "Точное имя устройства SEGGER, например «NRF52832_XXAA» — начните вводить для "
        "поиска. Обязательно для подключения.",
    "Exact SEGGER device name, e.g. \"NRF52832_XXAA\". Required to connect. The J-Link "
    "device database was not found, so there are no suggestions — install SEGGER J-Link "
    "software for autocomplete.":
        "Точное имя устройства SEGGER, например «NRF52832_XXAA». Обязательно для "
        "подключения. База устройств J-Link не найдена, подсказок не будет — установите "
        "SEGGER J-Link software для автодополнения.",
    "%1 %2 kHz": "%1 %2 кГц",
    "Could not open J-Link S/N %1: %2": "Не удалось открыть J-Link S/N %1: %2",
    "Could not connect to the target: %1": "Не удалось подключиться к таргету: %1",
    "Could not start RTT: %1": "Не удалось запустить RTT: %1",
    "RTT control block not found on the target yet — check that RTT is initialised in "
    "firmware and the target is running.":
        "Управляющий блок RTT ещё не найден на таргете — проверьте, что RTT "
        "инициализирован в прошивке и таргет запущен.",

    # --- CLI поверх CAN (clican) ---
    "CLI over CAN (PCAN)": "CLI через CAN (PCAN)",
    "CAN bus": "Шина CAN",
    "Tunnel": "Туннель",
    "Bit rate": "Скорость",
    "%1 Mbit/s": "%1 Мбит/с",
    "%1 kbit/s": "%1 кбит/с",
    "Node": "Узел",
    "Boards answer the broadcast query while this window is open. A node that is silent "
    "right now can be entered by number.":
        "Пока это окно открыто, платы отвечают на широковещательный запрос. Молчащий "
        "сейчас узел можно указать номером.",
    "Keep-alive": "Удержание туннеля",
    "A board leaves tunnelling mode %1 ms after the last packet addressed to it and goes "
    "back to its own UART.":
        "Плата выходит из режима туннелирования через %1 мс после последнего пакета на "
        "её адрес и возвращается к своему UART.",
    "Response timeout": "Таймаут ответа",
    "Warn when the node stays silent for this long. The channel stays open - a rebooting "
    "board comes back on its own. Zero disables it.":
        "Предупредить, если узел молчит дольше этого времени. Канал при этом остаётся "
        "открытым — перезагружающаяся плата вернётся сама. Ноль отключает проверку.",
    "in use by another application": "занят другим приложением",
    "node %1, %2": "узел %1, %2",
    "no node, %1": "узел не выбран, %1",
    "Node %1": "Узел %1",
    "Node %1 - no answer": "Узел %1 — нет ответа",
    "Select a node between %1 and %2: the CAN tunnel addresses a specific board, not the "
    "bus as a whole.":
        "Выберите узел от %1 до %2: туннель CAN обращается к конкретной плате, а не к "
        "шине целиком.",
    "Could not reach node %1: %2": "Не удалось обратиться к узлу %1: %2",
    "Could not send to node %1: %2": "Не удалось отправить узлу %1: %2",
    "Node %1 has not answered for %2 ms": "Узел %1 не отвечает уже %2 мс",
    "Unsupported CAN bit rate: %1 bit/s": "Неподдерживаемая скорость CAN: %1 бит/с",
    "Could not open the CAN channel: %1": "Не удалось открыть канал CAN: %1",
    "The CAN channel is closed": "Канал CAN закрыт",
    "CAN bus error: %1": "Ошибка шины CAN: %1",

    # --- Сообщения сессии ---
    "--- %1 opened ---": "--- %1 открыт ---",
    "--- closed ---": "--- закрыт ---",
    "--- device disconnected ---": "--- устройство отключено ---",
    "--- device is back, reopening ---": "--- устройство вернулось, открываю заново ---",
    "Device disconnected": "Устройство отключено",
    "Device is not present": "Устройства нет в системе",
    'Interface "%1" is not known.': "Интерфейс «%1» неизвестен.",
    'Plugin "%1" is not loaded.': "Плагин «%1» не загружен.",
    'Plugin "%1" could not create a channel.': "Плагин «%1» не смог создать канал.",
    "Could not open the interface.": "Не удалось открыть интерфейс.",
    "Could not reopen the interface.": "Не удалось открыть интерфейс заново.",

    # --- Загрузка плагинов ---
    "Not a Spotty interface plugin.": "Это не плагин интерфейса Spotty.",
    "Built against API version %1, this build expects %2.":
        "Собран для версии API %1, эта сборка ожидает %2.",
    "Plugin reports an empty id.": "Плагин сообщает пустой идентификатор.",
    'Another plugin already provides id "%1".':
        "Идентификатор «%1» уже занят другим плагином.",

    # --- Единицы измерения ---
    "B": "Б",
    "KiB": "КиБ",
    "MiB": "МиБ",
    "GiB": "ГиБ",
    "ms": "мс",
    " ms": " мс",
    " bytes": " байт",
    " lines": " строк",
    " entries": " записей",
    "%1 ms": "%1 мс",
    "%1 s": "%1 с",
    "just now": "только что",
    # --- Панель терминала и режимы вывода ---
    "What the output area shows": "Что показано в области вывода",
    "One interface": "Один интерфейс",
    "Two interfaces": "Два интерфейса",
    "Show line numbers": "Показывать номера строк",
    "Line numbers": "Номера строк",
    "Count from Here": "Считать отсюда",
    "Hide telemetry lines: values separated by the delimiter set in Settings. "
    "Right-click to change the delimiter":
        "Скрывать телеметрию: числа через разделитель, заданный в настройках. "
        "Разделитель можно сменить по правому клику",
    "Hide unreadable characters: control codes and invalid encoding. "
    "Right-click to choose how":
        "Скрывать нечитаемые символы: управляющие коды и битую кодировку. "
        "Способ показа — по правому клику",
    "Show as dots": "Точками",
    "Hide": "Скрывать",
    "Hide the whole line": "Скрывать строку целиком",
    "Comma (,)": "Запятая (,)",
    "Semicolon (;)": "Точка с запятой (;)",
    "Pipe (|)": "Вертикальная черта (|)",
    "Space character": "Пробел",
    "Custom…": "Другой…",
    "Delimiter character:": "Символ-разделитель:",
    "Side &panel": "&Боковая панель",
    "Show / hide the side panel": "Показать или скрыть боковую панель",

    # --- Строка состояния ---
    "RX %1   TX %2": "Принято %1   Отправлено %2",
    "Time since the interface was opened": "Сколько открыт интерфейс",

    # --- Настройки телеметрии ---
    "Telemetry delimiter": "Разделитель телеметрии",
    "Lines made only of numbers separated by this character can be hidden from the "
    "terminal — right-click the toolbar button for quick presets. Hidden lines still "
    "reach the chart, the search and the log.":
        "Строки из одних чисел через этот знак можно скрыть из терминала — быстрый выбор "
        "разделителя по правому клику на кнопке в панели. В график, поиск и журнал "
        "скрытые строки при этом попадают.",

    # --- Строка отправки ---
    "%1 of %2 — Tab for next": "%1 из %2 — Tab дальше",
    "%1 of %2": "%1 из %2",
    "Save as macro": "Сохранить как макрос",
    "Put into the send bar": "Положить в строку отправки",
    "Saved as a macro: %1": "Сохранено макросом: %1",
    "Macro: %1": "Макрос: %1",
    "Delete macros": "Удаление макросов",
    "Pick a preset or type the period in milliseconds":
        "Выберите готовый период или введите его в миллисекундах",
    "Find...": "Найти…",

    # --- Журналирование ---
    "Record": "Записывать",
    "Recording": "Идёт запись",
    "Recording unavailable": "Запись недоступна",
    "Everything": "Всё",
    "Messages only": "Только сообщения",
    "Telemetry only": "Только телеметрию",
    "Telemetry is a line made only of numbers separated by the delimiter set in Settings.":
        "Телеметрия — строка из одних чисел через разделитель, заданный в настройках.",
    "View in terminal": "Показать в терминале",
    "Reveal in Finder": "Показать в Finder",
    "Show in Explorer": "Показать в проводнике",
    "Open containing folder": "Открыть каталог",
    "Copy path": "Скопировать путь",
    "Delete log": "Удаление лога",
    "Delete %1 permanently?": "Удалить %1 безвозвратно?",
    "Cannot delete %1": "Не удалось удалить %1",
    "only %1 free": "свободно всего %1",
    "Files": "Файлы",
    "Contents": "Содержимое",
    "Leave empty to use the default location.": "Пусто — каталог по умолчанию.",
    "Placeholders: {interface}, {alias}, {date}, {time}.":
        "Подстановки: {interface}, {alias}, {date}, {time}.",
    "Colour codes make the file hard to read outside a terminal.":
        "Цветовые коды мешают читать файл вне терминала.",

    # --- Генератор ---
    "Sine": "Синус",
    "Square wave": "Меандр",
    "Triangle wave": "Треугольник",
    "Sawtooth wave": "Пила",
    "Wave period": "Период формы",
    "Amplitude": "Амплитуда",
    " packets": " посылок",
    "Period counted in packets, not milliseconds: the send interval is not kept exactly "
    "by the operating system, and a shape tied to the clock would drift.":
        "Период считается в посылках, а не в миллисекундах: интервал отправки система не "
        "выдерживает точно, и форма, привязанная к часам, поплыла бы.",

    # --- Генератор сигналов (signalgen) ---
    "Signal generator": "Генератор сигналов",
    "Virtual signal source": "Виртуальный источник сигналов",
    "Virtual math signal source": "Виртуальный источник математических сигналов",
    "Waveform": "Форма сигнала",
    "Cosine": "Косинус",
    "Square": "Меандр",
    "Triangle": "Треугольник",
    "Sawtooth": "Пила",
    "Noise": "Шум",
    "Chirp (rising frequency)": "Свип (растущая частота)",
    "Damped sine (retriggered)": "Затухающая синусоида (с перезапуском)",
    "Pulse train": "Импульсы",
    "Staircase": "Лестница",
    "All waveforms (6 columns)": "Все формы разом (6 колонок)",
    "Growing column count": "Растущее число колонок",
    "Period": "Период",
    "Amplitude": "Амплитуда",
    "Offset": "Смещение",
    "Sample interval": "Интервал отсчётов",
    "Output": "Вывод",
    "Prepend time column": "Первой колонкой — время",
    "Emit status text lines": "Слать текстовые строки состояния",
    "Added to every value; shifts the curve up or down.":
        "Прибавляется к каждому значению; поднимает или опускает кривую.",
    "How often a new line is emitted.": "Как часто выдаётся новая строка.",
    "Length of one cycle. Chirp and the retriggered sine use it as the starting period of "
    "a longer, repeating pattern.":
        "Длительность одного цикла. Свип и затухающая синусоида берут её как начальный "
        "период более длинного повторяющегося узора.",
    "Random jitter layered on top of the waveform, as a percentage of the amplitude.":
        "Случайный разброс поверх формы, в процентах от амплитуды.",
    "First column holds seconds elapsed since the channel opened - a steady reference axis, "
    "useful as a custom X axis in the chart panel.":
        "Первая колонка — секунды с открытия канала: ровная опорная ось, годится как своя "
        "ось X в плоттере.",
    "Occasionally sends a non-numeric line, like a device mixing log messages into "
    "telemetry - checks that the chart skips it instead of breaking.":
        "Изредка шлёт нечисловую строку, как устройство, мешающее сообщения с телеметрией, "
        "— проверяет, что плоттер её пропустит, а не сломается.",
    '"All waveforms" and "Growing column count" emit several columns at once - handy for '
    "testing the chart panel's series table, its colours, and how it reacts to a series "
    "appearing mid-stream.":
        "«Все формы разом» и «Растущее число колонок» выдают несколько колонок сразу — "
        "удобно проверять таблицу рядов плоттера, её цвета и то, как он встречает колонку, "
        "появившуюся посреди потока.",

    # --- Плоттер ---
    "Plotter": "Плоттер",
    "Buffer": "Буфер",
    "Jump to the newest data": "Перейти к свежим данным",
    "Jump to the newest data and keep following it":
        "Перейти к свежим данным и следовать за ними",
    "Resume drawing; data kept coming while paused":
        "Продолжить отрисовку; данные копились и на паузе",
    "Freeze the picture, not the data": "Заморозить картинку, но не данные",
    "Field separator": "Разделитель полей",
    "What the plot shows": "Что показывает график",
    "Settings saved for a particular device":
        "Настройки, сохранённые под конкретное устройство",
    # Подсказка в пустом списке профилей: строчная буква отличает её от имени профиля.
    "unsaved profile": "профиль не сохранён",
    "Save the current settings as a profile": "Сохранить текущие настройки профилем",
    "Delete this profile": "Удалить этот профиль",
    "New profile": "Новый профиль",
    "Profile name:": "Имя профиля:",
    "That name cannot be used for a file": "Такое имя не годится для файла",
    "Could not save the profile": "Не удалось сохранить профиль",
    "Plotter profile: %1": "Профиль плоттера: %1",
    "Not enough data for a histogram": "Данных для гистограммы недостаточно",
    "No spectrum: %1": "Спектра нет: %1",
    "%1: μ %2, σ %3": "%1: μ %2, σ %3",
    "%1 Hz": "%1 Гц",
    "resampled to an even grid": "приведено к равномерной сетке",
    "Showing: %1": "Показано: %1",
    "Time series": "Развёртка по времени",
    "Multi-plot": "Мультиплот",
    "XY (phase)": "XY (фазовый)",
    "Cumulative": "Накопление",
    "Histogram": "Гистограмма",
    "Spectrum": "Спектр",
    "Values against time": "Значения от времени",
    "One small plot per series, sharing the time axis":
        "По мини-графику на ряд, ось времени общая",
    "One series against another; time is not used":
        "Один ряд против другого; время не участвует",
    "Running sum from the start of the buffer": "Бегущая сумма от начала буфера",
    "How often each value occurs": "Как часто встречается каждое значение",
    "Amplitude against frequency": "Амплитуда от частоты",
    "Pick a column for the X axis to see a phase plot":
        "Выберите колонку для оси X, чтобы увидеть фазовый портрет",
    "Click to show or hide, double-click to change the colour":
        "Клик — показать или скрыть, двойной клик — сменить цвет",
    "Hide every series at once; click again to bring back the previous selection":
        "Скрыть все ряды разом; повторный клик вернёт прежний выбор",
    "Double-click to rename": "Двойной клик — переименовать",
    "Change colour…": "Сменить цвет…",
    "Rename…": "Переименовать…",
    "Set scale limits…": "Задать пределы шкалы…",
    "Change scale limits…": "Изменить пределы шкалы…",
    "Back to automatic scale": "Вернуть автомасштаб",
    "Clear this series only": "Очистить только этот ряд",
    "Scale limits": "Пределы шкалы",
    "Scale limits — %1": "Пределы шкалы — %1",
    "Minimum": "Минимум",
    "Maximum": "Максимум",
    "Measured: %1 … %2": "Измерено: %1 … %2",
    "Use measured": "Взять измеренные",
    "Minimum for %1:": "Минимум для %1:",
    "Maximum for %1:": "Максимум для %1:",
    "Separator character:": "Символ-разделитель:",
    "What goes on the X axis": "Что отложено по оси X",
    "Open in a separate window": "Открыть отдельным окном",
    "Clear the collected data": "Очистить накопленное",
    "Copy the plot as an image. Right-click to save a file":
        "Скопировать график картинкой. Правый клик — сохранить в файл",
    "Save to file…": "Сохранить в файл…",
    "Save plot": "Сохранить график",
    "PNG image (*.png)": "Изображение PNG (*.png)",
    "CSV file (*.csv)": "Файл CSV (*.csv)",
    "Plot copied to the clipboard": "График скопирован в буфер обмена",
    "Nothing to export yet": "Экспортировать пока нечего",
    "Saved %1": "Сохранено: %1",
    "Cannot save %1": "Не удалось сохранить %1",
    "Follow new data": "Следовать за новыми данными",
    "Reset vertical zoom": "Сбросить масштаб по вертикали",
    "Whole buffer": "Весь буфер",
    "Last 1 s": "Последняя 1 с",
    "Last 10 s": "Последние 10 с",
    "Last 1 min": "Последняя 1 мин",
    "Last 10 min": "Последние 10 мин",
    " samples": " отсчётов",
    "How many samples to keep. What part of them is on screen is set by scrolling and "
    "zooming the plot itself.":
        "Сколько отсчётов хранить. Какая их часть на экране — решают прокрутка и масштаб "
        "самого графика.",
    "Spotty — plotter": "Spotty — плоттер",
    "Chart": "График",
    "CSV chart": "График CSV",
    "Spotty — chart": "Spotty — график",
    "Plots numeric lines from the output, such as \"12.5,3,-7\".":
        "Строит график по числовым строкам вывода — например, «12.5,3,-7».",
    "Waiting for numeric lines in the output": "Ждём числовые строки в выводе",
    "Series": "Ряд",
    "Series colour": "Цвет ряда",
    "Column %1": "Колонка %1",
    "Separator": "Разделитель",
    "Comma": "Запятая",
    "Semicolon": "Точка с запятой",
    "Tab": "Табуляция",
    "Window": "Окно",
    " points": " точек",
    "X axis": "Ось X",
    "Time": "Время",
    "Which column supplies X. Time is honest when the device does not send a coordinate "
    "of its own.":
        "Какая колонка даёт X. Время честнее, когда устройство не шлёт свою координату.",
    "Pause": "Пауза",
    "PAUSED": "ПАУЗА",
    "Freezes the picture, not the data: collecting continues.":
        "Замораживает картинку, но не сбор: накопление продолжается.",
    "Open in window": "Открыть в окне",
    "Last": "Последнее",
    "Current": "Текущее",
    "Reset profile": "Сброс профиля",
    'Reset profile "%1" and rebuild the table from the current data?\n'
    "Series names and settings will be reset. Collected samples will be kept.":
        'Сбросить профиль «%1» и пересобрать таблицу по текущим данным?\n'
        "Имена рядов и настройки будут сброшены. Накопленные точки сохранятся.",
    "Min": "Мин",
    "Max": "Макс",
    "Avg": "Среднее",
    "Show current value": "Показывать текущее значение",
    "Show minimum": "Показывать минимум",
    "Show average": "Показывать среднее",
    "Show maximum": "Показывать максимум",
    "Export CSV": "Выгрузить CSV",
    "Save PNG": "Сохранить PNG",
    "Clear": "Очистить",
    "Export chart data": "Выгрузка данных графика",
    "Save chart image": "Сохранение снимка графика",
    "CSV files (*.csv)": "Файлы CSV (*.csv)",
    "PNG images (*.png)": "Изображения PNG (*.png)",
    "There is nothing to export yet.": "Пока нечего выгружать.",
    "Could not write %1": "Не удалось записать %1",
    "Saved to %1": "Сохранено в %1",

    # --- Отправка файла ---
    "Send file": "Отправка файла",
    "Sends a file to the interface in chunks, optionally encoded as base64.":
        "Отправляет файл в интерфейс порциями, при желании перекодировав в base64.",
    "No file selected": "Файл не выбран",
    "Encoding": "Кодирование",
    "Raw bytes": "Как есть",
    "Base64, wrapped": "Base64 с переносами",
    "Hex, 16 bytes per line": "Hex, по 16 байт в строке",
    "Chunk": "Порция",
    "Terminator": "Завершитель",
    "Appended after the whole payload. Escapes: \\r \\n \\t":
        "Дописывается после всего содержимого. Escape-последовательности: \\r \\n \\t",
    "Cancel": "Отмена",
    "Cancelled after %1.": "Отменено после %1.",
    "Cannot open the file: %1": "Не удалось открыть файл: %1",
    "The file is empty.": "Файл пуст.",
    "Open the interface first.": "Сначала откройте интерфейс.",
    "Sending %1 (%2)": "Отправка %1 (%2)",
    "Sent %1.": "Отправлено %1.",
    "File sent.": "Файл отправлен.",
    "File transfer interrupted.": "Передача файла прервана.",
    "The interface closed after %1 — the file was sent only partially.":
        "Интерфейс закрылся после %1 — файл отправлен не целиком.",

    # --- Раздел «Plugins» в настройках ---
    "Plugins": "Плагины",
    "Plugin": "Плагин",
    "Details": "Подробности",
    "Panels and data": "Панели и обработка данных",
    "Rejected": "Отклонены",
    "Searched directories": "Просмотренные каталоги",
    "Clearing a checkbox keeps the plugin out of the next start: a disabled interface "
    "plugin offers no devices, a disabled panel plugin builds no panels. Takes effect "
    "after restarting Spotty.":
        "Снятый флажок оставит плагин за бортом следующего запуска: выключенный плагин "
        "интерфейса не предложит ни одного устройства, выключенный плагин панели не "
        "построит ни одной панели. Вступает в силу после перезапуска Spotty.",
    "None — plugins are built into the executable.":
        "Нет — плагины вкомпилированы в исполняемый файл.",
    "Not a Spotty plugin of any known kind.": "Не плагин Spotty ни одного известного вида.",
    "Panel plugin reports an empty id.": "Панельный плагин сообщает пустой идентификатор.",
    "Another panel plugin already provides id \"%1\".":
        "Идентификатор «%1» уже занят другим панельным плагином.",
    "Panel id \"%1\" is already taken.": "Идентификатор панели «%1» уже занят.",
    "Plugin \"%1\" declares a panel with an empty id.":
        "Плагин «%1» объявил панель с пустым идентификатором.",
    "Built against panel API version %1, this build expects %2.":
        "Собран для версии панельного API %1, эта сборка ожидает %2.",

    # --- Разбор JSON (панель jsontree) ---
    "JSON": "JSON",
    "JSON tree": "Дерево JSON",
    "Field": "Поле",
    "Value": "Значение",
    "Rate": "Частота",
    "View": "Показ",
    "Framing": "Границы документов",
    "Pause parsing": "Приостановить разбор",
    "Resume parsing": "Продолжить разбор",
    "Clear the tree": "Очистить дерево",
    "Hide fields that stopped arriving": "Скрыть поля, которые перестали приходить",
    "Remove fields that stopped arriving": "Убрать поля, которые перестали приходить",
    "Expand everything": "Раскрыть всё",
    "Collapse everything": "Свернуть всё",
    "Expand everything below": "Раскрыть всё ниже",
    "Flash a field when its value changes\nRight-click to set how long it glows":
        "Подсвечивать поле при изменении значения\n"
        "Правая кнопка — насколько долго оно горит",
    "Flash duration": "Длительность вспышки",
    "Milliseconds:": "Миллисекунды:",
    "Other…": "Другое…",
    "The panel has a button for this too, and the same button sets the duration by "
    "right-click.":
        "В самой панели для этого есть кнопка, и она же задаёт длительность по правому "
        "щелчку.",
    "Copy value": "Копировать значение",
    "%1 fields · %2 documents": "полей: %1 · документов: %2",
    "Documents: %1\nText lines skipped: %2\nMalformed: %3\n"
    "Abandoned: %4\nPaths rejected by limits: %5":
        "Документов: %1\nПропущено текстовых строк: %2\nБитых: %3\n"
        "Брошено накоплений: %4\nОтвергнуто пределами: %5",
    "Node limit reached (%1). New fields are ignored. Increase the field limit in settings "
    "or remove fields that stopped arriving.":
        "Достигнут предел полей (%1). Новые поля не добавляются. Увеличьте предел в "
        "настройках или удалите поля, которые перестали приходить.",
    "Array identity field": "Ключ идентификации массива",
    "Objects inside an array are told apart by this field, for example id. If the key is "
    "empty or missing from an element, its position is used; reordering the array changes "
    "which object belongs to each position. This applies when array elements are shown.":
        "По этому полю различаются объекты внутри массива — например, id. Если ключ пуст "
        "или отсутствует в элементе, используется позиция; при изменении порядка позиции "
        "могут соответствовать другим объектам. Это действует, когда элементы массивов "
        "показываются отдельно.",
    "Field limit": "Предел числа полей",
    "Once reached, new fields are ignored and the ones already there keep updating. A "
    "stream that uses random ids will hit this quickly.":
        "По достижении новые поля не заводятся, а уже заведённые продолжают обновляться. "
        "Поток со случайными идентификаторами упирается в предел быстро.",
    "Maximum depth": "Наибольшая глубина",
    "Deeper subtrees are shown collapsed into a single value.":
        "Более глубокие поддеревья показываются свёрнутыми в одно значение.",
    "Children per branch": "Детей на ветку",
    "Multi-line JSON limit": "Предел многострочного JSON",
    "How many lines one pretty-printed document may span.":
        "Сколько строк может занимать один документ с отступами.",
    "Give up on unclosed JSON after": "Бросать незакрытый JSON через",
    "A lost closing brace would otherwise swallow everything that follows.":
        "Иначе потерянная закрывающая скобка проглотит весь последующий поток.",
    "Flash a field when its value changes": "Подсвечивать поле при изменении значения",

    # --- Виртуальный источник JSON (jsongen) ---
    "JSON source": "Источник JSON",
    "Virtual JSON source": "Виртуальный источник JSON",
    "Virtual JSON telemetry source": "Виртуальный источник телеметрии в JSON",
    "Shape": "Форма",
    "Document shape": "Форма документа",
    "Flat object": "Плоский объект",
    "Nested object": "Вложенный объект",
    "Array of objects": "Массив объектов",
    "Mixed (rotates through all three)": "Вперемешку (по кругу все три)",
    '"Mixed" alternates shapes from document to document - the case a parser is most '
    "likely to get wrong.":
        "«Вперемешку» меняет форму от документа к документу — случай, на котором разбор "
        "ошибается чаще всего.",
    "Fields per object": "Полей в объекте",
    "Nesting depth": "Глубина вложенности",
    "Only used by the nested and mixed shapes.":
        "Действует только для вложенной и смешанной формы.",
    "Objects per array": "Объектов в массиве",
    "Use random ids": "Случайные идентификаторы",
    "Every array element gets a brand new id, so the tree grows without bound - this is "
    "what a node limit is for.":
        "Каждый элемент массива получает новый идентификатор, и дерево растёт без предела "
        "— ровно то, ради чего предел и заведён.",
    "Document interval": "Период документов",
    "Different rates per field": "Разная частота у разных полей",
    "Some fields come with every document, some every 5th, some every 25th. A field that "
    "is not due is left out of the document entirely - without that there is nothing for "
    "a rate column to show.":
        "Одни поля приходят с каждым документом, другие с каждым пятым, третьи с каждым "
        "двадцать пятым. Поле, которому не подошёл черёд, из документа убирается целиком — "
        "иначе колонке частоты нечего было бы показывать.",
    "Corrupt documents": "Битые документы",
    "Truncated tails, missing braces, stray commas - a parser must skip these instead of "
    "breaking or littering its output.":
        "Обрубленные хвосты, потерянные скобки, лишние запятые — разбор обязан их "
        "пропускать, а не ломаться и не засорять вывод.",
    "Emit plain log lines": "Слать обычные текстовые строки",
    "Ordinary text mixed into the telemetry, the way real firmware does it.":
        "Обычный текст вперемешку с телеметрией — так ведёт себя настоящая прошивка.",
    "Layout": "Раскладка",
    "One document per line": "По документу на строку",
    "Pretty-printed over several lines": "С отступами на несколько строк",
    "Alternate between the two": "Чередовать оба",
    "Split documents into two packets": "Разбивать документ на два пакета",
    "Breaks the stream mid-line, the way a polled source does. A reader must wait for the "
    "line to finish instead of parsing half of it.":
        "Рвёт поток посреди строки, как это делает опрашиваемый источник. Читатель обязан "
        "дождаться конца строки, а не разбирать её половину.",
    "Drift": "Дрейф",
    "Structure drift": "Дрейф структуры",
    "Off": "Выключен",
    "Keep adding new keys": "Добавлять новые ключи",
    "Keys come and go": "Ключи появляются и исчезают",
    "Checks that a tree grows with the stream and shows what stopped coming.":
        "Проверяет, что дерево растёт вместе с потоком и показывает то, что перестало "
        "приходить.",
    "Drift every": "Дрейф каждые",
    "documents": "документов",
    "lines": "строк",

    # --- Прочее ---
    "Start / stop recording": "Начать или остановить запись",
    # --- Транспорт tcptunnel: UART удалённой машины по raw TCP ---
    "TCP tunnel (remote UART)": "TCP-туннель (UART удалённой машины)",
    "New connection": "Новое подключение",
    "New connection…": "Новое подключение…",
    "Remove": "Удалить",
    "Remove connection": "Удалить подключение",
    "Disable plugin": "Отключить плагин",
    'Disable plugin "%1"?': 'Отключить плагин «%1»?',
    "Disable this plugin and all its devices after restarting Spotty.":
        "Отключить этот плагин и все его устройства после перезапуска Spotty.",
    "All devices provided by this plugin will be unavailable after restarting Spotty. "
    "You can enable it again in Settings → Plugins.":
        "Все устройства этого плагина станут недоступны после перезапуска Spotty. "
        "Включить его снова можно в разделе «Настройки → Плагины».",
    "Remove this saved connection. Nothing is changed on the remote side.":
        "Удалить сохранённое подключение. На удалённой стороне ничего не изменится.",
    "Plugin %1 will be disabled after restarting Spotty.":
        "Плагин %1 будет отключён после перезапуска Spotty.",
    "Remove \"%1\" from Spotty?": "Удалить «%1» из Spotty?",
    "Only the saved connection is removed. Nothing is changed on the remote side.":
        "Удаляется только сохранённое подключение. На удалённой стороне ничего не меняется.",
    "Advanced": "Дополнительно",
    "Host": "Хост",
    "Network": "Сеть",
    "Password": "Пароль",
    "Status": "Состояние",
    "Result": "Результат",
    "Serial port": "Последовательный порт",
    "SSH port": "Порт SSH",
    "User name": "Имя пользователя",
    "Key file": "Файл ключа",
    "Key passphrase": "Пароль ключа",
    "bps": "бод",
    "Connection timeout": "Таймаут соединения",
    "Reconnect automatically": "Переподключаться автоматически",
    "Keep trying when the connection drops: the board rebooted, the network blinked or the agent was restarted.":
        "Пробовать снова, когда соединение оборвалось: плата перезагрузилась, пропала сеть "
        "или перезапустили агента.",
    "IP address or host name of the machine where the agent runs. Hosts found by the scan below are offered in the list.":
        "IP-адрес или имя машины, где работает агент. Хосты, найденные поиском ниже, "
        "предлагаются в списке.",
    "The first agent on a machine listens on 7777, the next ones on 7778, 7779 and so on - one agent serves one serial port.":
        "Первый агент на машине слушает порт 7777, следующие — 7778, 7779 и так далее: "
        "один агент обслуживает один последовательный порт.",
    "Find on the network": "Поиск в сети",
    "All networks of this computer": "Все сети этого компьютера",
    "Pick a network of this computer or type addresses and networks yourself: 192.168.1.0/24, 10.0.0.5":
        "Выберите сеть этого компьютера или введите адреса и сети сами: 192.168.1.0/24, 10.0.0.5",
    "Where an open port is found, the next three are checked as well: that is where further agents of the same machine listen.":
        "Где найден открытый порт, проверяются и три следующих: на них слушают остальные "
        "агенты той же машины.",
    "Scan network": "Искать в сети",
    "Not scanned yet.": "Поиск ещё не запускался.",
    "Scanning %1: %2 of %3 addresses checked, found: %4":
        "Поиск в %1: проверено адресов %2 из %3, найдено: %4",
    "Scan of %1 finished, found: %2": "Поиск в %1 закончен, найдено: %2",
    "Nothing found in %1.": "В %1 ничего не найдено.",
    "local networks": "сетях этого компьютера",
    "Almost every address answers: a router, VPN or proxy accepts connections on behalf of the hosts, so this list is probably not real.":
        "Отвечает почти каждый адрес: роутер, VPN или прокси принимает соединения за хосты, "
        "поэтому этот список, скорее всего, ненастоящий.",
    "Ignored %1 address(es) that accept connections on every port: a router, VPN or proxy answers for them.":
        "Пропущено адресов, принимающих соединения на любой порт: %1. За них отвечает роутер, "
        "VPN или прокси.",
    "No active IPv4 network was found on this computer. Enter a range to scan, for example 192.168.1.0/24.":
        "На этом компьютере нет активной сети IPv4. Введите диапазон для поиска, например "
        "192.168.1.0/24.",
    "\"%1\" is not an IPv4 address or network (expected like 192.168.1.0/24).":
        "«%1» — не адрес IPv4 и не сеть (нужно вроде 192.168.1.0/24).",
    "The range \"%1\" is too large (at most %2 addresses).":
        "Диапазон «%1» слишком велик (не больше %2 адресов).",
    "The range is too large (more than %1 addresses).":
        "Диапазон слишком велик (больше %1 адресов).",
    "Cannot connect to %1:%2: %3": "Не удаётся подключиться к %1:%2: %3",
    "Invalid port.": "Неверный порт.",
    "The host is not set.": "Адрес не задан.",
    "Connection to %1:%2 lost, reconnecting…": "Соединение с %1:%2 потеряно, переподключаюсь…",
    "Connection to %1:%2 was closed right away.": "Соединение с %1:%2 тут же закрыли.",
    "Connection closed by %1:%2. If the agent is running, check that the serial port is connected on the remote machine.":
        "Соединение закрыто стороной %1:%2. Если агент запущен, проверьте, что "
        "последовательный порт подключён на удалённой машине.",
    "timed out": "время вышло",

    # --- Установка агента по ssh ---
    "Agent on the machine": "Агент на машине",
    "Find serial ports on the machine...": "Найти последовательные порты на машине...",
    "Install or update the agent...": "Установить или обновить агента...",
    "Remove the agent from the machine...": "Удалить агента с машины...",
    "Forget the saved SSH host key": "Забыть сохранённый ключ SSH-хоста",
    "Press \"Find serial ports on the machine\" - Spotty will ask for the SSH user name and password.":
        "Нажмите «Найти последовательные порты на машине» — Spotty спросит имя пользователя "
        "и пароль SSH.",
    "The port of the machine that is forwarded. Virtual consoles (tty1...) and ports without hardware are left out of the list.":
        "Порт машины, который пробрасывается. Виртуальные консоли (tty1...) и порты без "
        "железа в списке не показываются.",
    "Set when the agent is installed: the connection itself is plain TCP and carries no settings. To change it, install again.":
        "Задаётся при установке агента: само соединение — чистый TCP и настроек не несёт. "
        "Чтобы изменить, установите агента заново.",
    "Data bits, parity and stop bits.": "Биты данных, чётность и стоповые биты.",
    "Start at boot": "Запускать при загрузке",
    "Install a systemd service. Needs systemd on the machine.":
        "Поставить сервис systemd. Нужен systemd на машине.",
    "All interfaces": "Все интерфейсы",
    "All interfaces, including IPv6": "Все интерфейсы, включая IPv6",
    "This machine only": "Только эта машина",
    "Allowed clients": "Разрешённые клиенты",
    "Optional protection: addresses and networks, comma separated (192.168.1.0/24, 10.0.0.5). Empty - anyone who can reach the port. The connection has no password, so this list is the only protection.":
        "Необязательная защита: адреса и сети через запятую (192.168.1.0/24, 10.0.0.5). "
        "Пусто — любой, кто доберётся до порта. У соединения нет пароля, поэтому этот "
        "список — единственная защита.",
    "SSH access to %1": "Доступ по SSH к %1",
    "the machine": "машине",
    "look at the machine and list its serial ports": "осмотреть машину и перечислить её последовательные порты",
    "install the agent": "установить агента",
    "remove the agent": "удалить агента",
    "Spotty signs in over SSH to %1. The user needs root rights or sudo. Nothing entered here is saved.":
        "Spotty входит по SSH, чтобы %1. Пользователю нужны права root или sudo. Всё, что "
        "введено здесь, нигде не сохраняется.",
    "Also used for sudo. Leave empty to sign in through ssh-agent.":
        "Используется и для sudo. Оставьте пустым, чтобы войти через ssh-agent.",
    "Optional: path to a private key (for example ~/.ssh/id_ed25519). The password is then used for sudo only.":
        "Необязательно: путь к закрытому ключу (например, ~/.ssh/id_ed25519). Пароль тогда "
        "используется только для sudo.",
    "Enter the address of the machine first (the Host field).":
        "Сначала введите адрес машины (поле «Хост»).",
    "Enter the ssh user name.": "Введите имя пользователя ssh.",
    "Spotty has no saved ssh key for %1:%2.": "У Spotty нет сохранённого ключа ssh для %1:%2.",
    "Choose the serial port first: press \"Find serial ports on the machine\" and pick one.":
        "Сначала выберите последовательный порт: нажмите «Найти последовательные порты на "
        "машине» и выберите один.",
    "This build of Spotty has no ssh support (libssh2 was not available when it was built), so the agent cannot be installed from here.":
        "В этой сборке Spotty нет поддержки ssh (при сборке не нашлась libssh2), поэтому "
        "установить агента отсюда нельзя.",
    "The previous operation on this connection is still running.":
        "Предыдущая операция с этим подключением ещё идёт.",
    "%1. Serial ports found: %2. First free port for an agent: %3.":
        "%1. Найдено последовательных портов: %2. Первый свободный порт для агента: %3.",
    "Checking that the agent answers...": "Проверяю, что агент отвечает...",
    "Installed: the agent listens on %1:%2 (%3, %4 %5). You can open this connection now.":
        "Установлено: агент слушает %1:%2 (%3, %4 %5). Теперь подключение можно открывать.",
    "The agent was installed and started, but port %1 of %2 does not answer from here. Check the firewall of the machine, the listen address and the network.":
        "Агент установлен и запущен, но порт %1 машины %2 отсюда не отвечает. Проверьте "
        "файрвол машины, адрес прослушивания и сеть.",
    "The agent on port %1 was removed from the machine. You can remove this connection now.":
        "Агент на порту %1 удалён с машины. Теперь можно удалить и это подключение.",

    # --- Ход и ошибки установщика ---
    "Connecting to %1:%2...": "Подключаюсь к %1:%2...",
    "Cannot connect to %1:%2 over ssh: %3": "Не удаётся подключиться к %1:%2 по ssh: %3",
    "Signing in as %1...": "Вхожу как %1...",
    "Cannot sign in as %1: %2": "Не удаётся войти как %1: %2",
    "Saved the host key %1": "Ключ хоста сохранён: %1",
    "Looking at the machine...": "Осматриваю машину...",
    "Machine: %1": "Машина: %1",
    "Looking for serial ports...": "Ищу последовательные порты...",
    "Serial ports found: %1": "Найдено последовательных портов: %1",
    "Uploading the files...": "Загружаю файлы...",
    "Installing...": "Устанавливаю...",
    "Removing the agent...": "Удаляю агента...",
    "Cancelled.": "Отменено.",
    "no systemd": "без systemd",
    "exit code %1": "код возврата %1",
    "Installation failed: %1": "Установка не удалась: %1",
    "Removal failed: %1": "Удаление не удалось: %1",
    "The port search failed: %1": "Поиск портов не удался: %1",
    "Could not examine the machine: %1": "Не удалось осмотреть машину: %1",
    "The command did not complete.": "Команда не завершилась.",
    "Cannot write %1 on the machine: %2": "Не удаётся записать %1 на машине: %2",
    "Cannot create a temporary directory in %1 on the machine.":
        "Не удаётся создать временный каталог в %1 на машине.",
    "The detection script is missing from this build of Spotty.":
        "В этой сборке Spotty нет скрипта определения машины.",
    "The installation files are missing from this build of Spotty.":
        "В этой сборке Spotty нет файлов установки.",
    "The removal script is missing from this build of Spotty.":
        "В этой сборке Spotty нет скрипта удаления.",
    "This build of Spotty has no agent for %1.": "В этой сборке Spotty нет агента для %1.",
    "No agent is built for this machine.": "Для этой машины агент не собран.",
    "The agent does not start here (\"%1\"). Detected: %2.":
        "Агент здесь не запускается («%1»). Определено: %2.",
    "There is no agent on port %1 of this machine.": "На порту %1 этой машины агента нет.",
    "This machine does not run systemd, so the agent cannot be started at boot. Untick \"Start at boot\" to run it until the next reboot.":
        "На этой машине нет systemd, поэтому запускать агента при загрузке нельзя. Снимите "
        "«Запускать при загрузке», чтобы он работал до следующей перезагрузки.",
    "Port %1 on the machine is already used by another program. Choose another port (%2 is free).":
        "Порт %1 на машине уже занят другой программой. Выберите другой порт (%2 свободен).",
    "Port %1 is already used by the agent for %2. Choose another port (%3 is free) or remove that agent first.":
        "Порт %1 уже занят агентом для %2. Выберите другой порт (%3 свободен) или сначала "
        "удалите того агента.",
    "You are signed in as %1, not root, and sudo is not installed on the machine. Sign in as root or install sudo.":
        "Вы вошли как %1, а не root, и sudo на машине не установлен. Войдите как root или "
        "установите sudo.",
    "sudo did not accept the password. Enter the password of the account %1 in the Password field - it is used for sudo as well, also when you sign in with a key.":
        "sudo не принял пароль. Введите пароль учётной записи %1 в поле «Пароль» — он "
        "используется и для sudo, в том числе при входе по ключу.",
    "The user %1 is not allowed to use sudo on this machine. Sign in as root or as a user with sudo rights.":
        "Пользователю %1 не разрешён sudo на этой машине. Войдите как root или как "
        "пользователь с правами sudo.",
    "The ssh host key of %1 is not known yet:\n%2\nCheck that this is your machine (on it: ssh-keygen -lf /etc/ssh/ssh_host_ed25519_key.pub). If it matches, press the same button again to trust this machine.":
        "SSH-ключ хоста %1 пока неизвестен:\n%2\nУбедитесь, что это ваша машина (на ней: "
        "ssh-keygen -lf /etc/ssh/ssh_host_ed25519_key.pub). Если отпечаток совпадает, нажмите "
        "ту же кнопку ещё раз — Spotty доверится этой машине.",
    "The ssh host key of %1 has CHANGED (now %2). Someone may be intercepting the connection, or the machine was reinstalled. Nothing was sent. If you are sure, press \"Forget the saved host key\" and try again.":
        "SSH-ключ хоста %1 ИЗМЕНИЛСЯ (теперь %2). Возможно, соединение перехватывают, а "
        "возможно, машину переустановили. Ничего не отправлено. Если уверены, нажмите «Забыть "
        "сохранённый ключ SSH-хоста» и повторите.",
    "The ssh host key of %1 does not match the one in your ~/.ssh/known_hosts (now %2). Someone may be intercepting the connection, or the machine was reinstalled. Nothing was sent. Fix known_hosts if you are sure.":
        "SSH-ключ хоста %1 не совпадает с записью в вашем ~/.ssh/known_hosts (теперь %2). "
        "Возможно, соединение перехватывают, а возможно, машину переустановили. Ничего не "
        "отправлено. Если уверены, исправьте known_hosts.",

    # --- Сведения о машине и параметры агента ---
    "The agent runs on Linux only, and this machine runs %1.":
        "Агент работает только в Linux, а эта машина работает под %1.",
    "The machine did not report what system it runs.": "Машина не сообщила, какая на ней система.",
    "No agent is built for the package architecture \"%1\".":
        "Для архитектуры пакетов «%1» агент не собран.",
    "ARMv5 and older processors are not supported by the agent (\"%1\").":
        "Процессоры ARMv5 и старше агент не поддерживает («%1»).",
    "No agent is built for the architecture \"%1\".": "Для архитектуры «%1» агент не собран.",
    "Choose the serial port of the remote machine.": "Выберите последовательный порт удалённой машины.",
    "The serial port must be an absolute path such as /dev/ttyUSB0.":
        "Последовательный порт должен быть абсолютным путём вроде /dev/ttyUSB0.",
    "Unsupported baud rate %1.": "Скорость %1 не поддерживается.",
    "The frame format must look like 8N1.": "Формат кадра должен выглядеть как 8N1.",
    "Unknown flow control \"%1\".": "Неизвестное управление потоком «%1».",
    "The port must be between 1 and 65535.": "Порт должен быть от 1 до 65535.",
    "The listen address \"%1\" is not valid.": "Адрес прослушивания «%1» недопустим.",
    "\"%1\" in the list of allowed clients is not an address or network.":
        "«%1» в списке разрешённых клиентов — не адрес и не сеть.",

    # --- Транспорт ssh (libssh2) ---
    "libssh2 could not be initialised": "Не удалось инициализировать libssh2",
    "cannot resolve the address": "не удаётся разрешить адрес",
    "connection failed": "соединение не удалось",
    "cannot create an ssh session": "не удаётся создать сеанс ssh",
    "the server did not answer the ssh handshake (is it an ssh server?)":
        "сервер не ответил на обмен ключами ssh (это точно сервер ssh?)",
    "ssh handshake failed: %1": "обмен ключами ssh не удался: %1",
    "the server did not present a host key": "сервер не предъявил ключ хоста",
    "no session": "нет сеанса",
    "not connected": "нет соединения",
    "unknown error": "неизвестная ошибка",
    "the server rejected the password or the key": "сервер отверг пароль или ключ",
    "the server does not accept this key": "сервер не принимает этот ключ",
    "the server does not allow key authentication": "сервер не разрешает вход по ключу",
    "cannot read the key file or the passphrase is wrong":
        "не удаётся прочитать файл ключа, или неверен пароль ключа",
    "enter a password or a key file": "введите пароль или файл ключа",
    "enter a password or a key file (no ssh-agent key was accepted)":
        "введите пароль или файл ключа (ни один ключ ssh-agent не принят)",
    "cannot open an ssh channel: %1": "не удаётся открыть канал ssh: %1",
    "cannot run the command: %1": "не удаётся выполнить команду: %1",
    "cannot send data to the command: %1": "не удаётся передать данные команде: %1",

}

#: Переводы форм множественного числа: source -> (одна, несколько, много).
#: Русский требует трёх форм, и Qt ожидает их именно в этом порядке.
PLURALS = {
    "%n element(s)": ("%n элемент", "%n элемента", "%n элементов"),
    "%n s ago": ("%n секунду назад", "%n секунды назад", "%n секунд назад"),
    "%n min ago": ("%n минуту назад", "%n минуты назад", "%n минут назад"),
    "%n h ago": ("%n час назад", "%n часа назад", "%n часов назад"),
    "%n d ago": ("%n день назад", "%n дня назад", "%n дней назад"),
    "Selected: %1 (%n line(s))": ("Выделено: %1 (%n строка)", "Выделено: %1 (%n строки)",
                                  "Выделено: %1 (%n строк)"),
    "%n line(s)": ("%n строка", "%n строки", "%n строк"),
    "%n file(s)": ("%n файл", "%n файла", "%n файлов"),
    "%n series": ("%n ряд", "%n ряда", "%n рядов"),
    "%n field(s) removed": ("убрано %n поле", "убрано %n поля", "убрано %n полей"),
    "%n point(s)": ("%n точка", "%n точки", "%n точек"),
    "Delete %n selected macro(s)?": ("Удалить выделенный макрос?",
                                     "Удалить %n выделенных макроса?",
                                     "Удалить %n выделенных макросов?"),
    "Export %n selected macro(s)": ("Выгрузить выделенный макрос",
                                    "Выгрузить %n выделенных макроса",
                                    "Выгрузить %n выделенных макросов"),
    "%n error(s)": ("%n ошибка", "%n ошибки", "%n ошибок"),
    "  ·  %n error(s)": ("  ·  %n ошибка", "  ·  %n ошибки", "  ·  %n ошибок"),
    "%n packet(s) sent": ("отправлена %n посылка", "отправлено %n посылки",
                          "отправлено %n посылок"),
    "%n macro(s) imported": ("импортирован %n макрос", "импортировано %n макроса",
                             "импортировано %n макросов"),
    "Delete %n selected log file(s) permanently?":
        ("Удалить выбранный файл журнала без возможности восстановления?",
         "Удалить %n выбранных файла журнала без возможности восстановления?",
         "Удалить %n выбранных файлов журнала без возможности восстановления?"),
    "Deleted %n log file(s).": ("Удалён %n файл журнала.",
                                 "Удалено %n файла журнала.",
                                 "Удалено %n файлов журнала."),
    "Could not send %n byte(s).": ("Не удалось отправить %n байт.",
                                   "Не удалось отправить %n байта.",
                                   "Не удалось отправить %n байт."),
}


def escape(text: str) -> str:
    """Экранирует символы, значимые для XML."""
    return (text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;"))


def unescape(text: str) -> str:
    """Обратное преобразование: в словаре ключи записаны обычным текстом."""
    # &apos; сюда попадает от lupdate: апостроф в исходной строке он экранирует, а в
    # словаре ключи записаны обычным текстом, и без этой замены строка не находилась.
    return (text.replace("&quot;", '"').replace("&apos;", "'").replace("&amp;", "&")
                .replace("&lt;", "<").replace("&gt;", ">"))


def translate_message(block: str, missing: list[str], force: bool) -> tuple[str, bool]:
    """Заполняет перевод в одном блоке <message>.

    Возвращает изменённый блок и признак того, что перевод был проставлен.
    """
    # Уже переведённое не трогаем: правки из Qt Linguist должны переживать запуск.
    # Исключение — режим --force, когда словарь исправили и нужно раскатать правку.
    if not force and 'type="unfinished"' not in block:
        return block, False

    source_match = re.search(r"<source>(.*?)</source>", block, re.S)
    if not source_match:
        return block, False

    source = unescape(source_match.group(1))

    if "<numerusform>" in block:
        forms = PLURALS.get(source)
        if not forms:
            missing.append(source)
            return block, False
        body = "".join(f"<numerusform>{escape(form)}</numerusform>" for form in forms)
    else:
        translation = TRANSLATIONS.get(source)
        if translation is None:
            missing.append(source)
            return block, False
        body = escape(translation)

    updated = re.sub(r"<translation[^>]*>.*?</translation>",
                     f"<translation>{body}</translation>", block, flags=re.S)
    return updated, True


def main() -> int:
    # --force перезаписывает и уже готовые переводы. Нужен, когда формулировку в словаре
    # исправили: без него правка осталась бы только в скрипте и до интерфейса не дошла.
    force = "--force" in sys.argv[1:]

    text = TS_FILE.read_text(encoding="utf-8")
    missing: list[str] = []
    filled = 0

    def handle(match: re.Match) -> str:
        nonlocal filled
        block, changed = translate_message(match.group(0), missing, force)
        filled += int(changed)
        return block

    text = re.sub(r"<message[^>]*>.*?</message>", handle, text, flags=re.S)
    TS_FILE.write_text(text, encoding="utf-8")

    print(f"переведено: {filled}")
    if missing:
        print(f"без перевода: {len(set(missing))}")
        for source in sorted(set(missing)):
            print(f"  {source!r}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
