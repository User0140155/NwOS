#ifndef NWOS_I18N_H
#define NWOS_I18N_H

#define UI_LANG_MAX 8
extern char cfg_lang[UI_LANG_MAX];

#define NWOS_UI_STRINGS(X) \
    X(UI_LANG_TITLE, "Select language", "Выберите язык", "Виберіть мову") \
    X(UI_LANG_PROMPT, "Choose the installer language:", "Выберите язык установщика:", "Виберіть мову інсталятора:") \
    X(UI_LANG_OPTIONS, "1 English   2 Russian   3 Ukrainian", "1 English   2 Русский   3 Українська", "1 English   2 Російська   3 Українська") \
    X(UI_LANG_KEY, "1/2/3: select   Enter: confirm   Esc: cancel", "1/2/3: выбор   Enter: подтвердить   Esc: отмена", "1/2/3: вибір   Enter: підтвердити   Esc: скасувати") \
    X(UI_LANG_SELECTED, "Selected:", "Выбрано:", "Вибрано:") \
    X(UI_ANY_KEY, "Press any key to continue.", "Нажмите любую клавишу для продолжения.", "Натисніть будь-яку клавішу для продовження.") \
    X(UI_KEY_SELECT, "Arrows: select   Enter: confirm   Esc: cancel", "Стрелки: выбор   Enter: подтвердить   Esc: отмена", "Стрілки: вибір   Enter: підтвердити   Esc: скасувати") \
    X(UI_KEY_CONTINUE, "Up/Down: select   Enter: continue   Esc: cancel", "Вверх/Вниз: выбор   Enter: продолжить   Esc: отмена", "Вгору/Вниз: вибір   Enter: продовжити   Esc: скасувати") \
    X(UI_PREFLIGHT_TITLE, "Important - disk safety", "Важно - безопасность диска", "Важливо - безпека диска") \
    X(UI_PREFLIGHT_L1, "New installs use a separate FAT EFI boot partition and NwFS.", "Новая установка создаёт отдельный FAT EFI-раздел и NwFS.", "Нова установка створює окремий FAT EFI-розділ і NwFS.") \
    X(UI_PREFLIGHT_L2, "Updates replace only /sys/kernel.elf and EFI /BOOT/KERNEL.ELF.", "Обновления заменяют только /sys/kernel.elf и EFI /BOOT/KERNEL.ELF.", "Оновлення замінюють лише /sys/kernel.elf та EFI /BOOT/KERNEL.ELF.") \
    X(UI_PREFLIGHT_L3, "Existing settings, user files, apps and other EFI files are preserved.", "Настройки, файлы пользователя, программы и другие EFI-файлы сохраняются.", "Налаштування, файли користувача, програми та інші EFI-файли зберігаються.") \
    X(UI_PREFLIGHT_L4, "Whole-disk mode can replace MBR/GPT; part-disk mode needs MBR.", "Режим всего диска может заменить MBR/GPT; режим части диска требует MBR.", "Режим усього диска може замінити MBR/GPT; режим частини диска потребує MBR.") \
    X(UI_PREFLIGHT_L5, "Back up important files before changing any partition table.", "Перед изменением таблицы разделов сохраните важные файлы.", "Перед зміною таблиці розділів збережіть важливі файли.") \
    X(UI_PREFLIGHT_L6, "If no free space exists, cancel and create unallocated space", "Если свободного места нет, отмените и создайте неразмеченное пространство", "Якщо вільного місця немає, скасуйте та створіть нерозподілений простір") \
    X(UI_PREFLIGHT_L7, "with a trusted partition manager in your current operating system.", "с помощью надёжного менеджера разделов в текущей ОС.", "за допомогою надійного менеджера розділів у поточній ОС.") \
    X(UI_PREFLIGHT_KEY, "Enter: continue   Esc: return without writing to disk", "Enter: продолжить   Esc: вернуться без записи на диск", "Enter: продовжити   Esc: повернутися без запису на диск") \
    X(UI_SETUP_HOST_TITLE, "Account setup - Hostname", "Настройка учётной записи - Имя хоста", "Налаштування облікового запису - Ім'я хоста") \
    X(UI_SETUP_HOST_PROMPT, "Hostname [nwos]:", "Имя хоста [nwos]:", "Ім'я хоста [nwos]:") \
    X(UI_SETUP_HOST_HINT, "Use lowercase letters, digits and hyphens.", "Используйте строчные буквы, цифры и дефисы.", "Використовуйте малі літери, цифри та дефіси.") \
    X(UI_SETUP_HOST_INVALID, "Invalid hostname. Use letters, digits and '-'.", "Некорректное имя хоста. Буквы, цифры и '-'.", "Некоректне ім'я хоста. Літери, цифри та '-'.") \
    X(UI_SETUP_USER_TITLE, "Account setup - Username", "Настройка учётной записи - Имя пользователя", "Налаштування облікового запису - Ім'я користувача") \
    X(UI_SETUP_USER_PROMPT, "Username [user]:", "Имя пользователя [user]:", "Ім'я користувача [user]:") \
    X(UI_SETUP_USER_HINT, "1-31 characters: a-z, 0-9, underscore or hyphen; root is reserved.", "1-31 символ: a-z, 0-9, подчёркивание или дефис; root зарезервирован.", "1-31 символ: a-z, 0-9, підкреслення або дефіс; root зарезервовано.") \
    X(UI_SETUP_USER_INVALID, "Invalid username. Use 1-31 valid characters; root is reserved.", "Некорректное имя. 1-31 допустимый символ; root зарезервирован.", "Некоректне ім'я. 1-31 допустимий символ; root зарезервовано.") \
    X(UI_SETUP_PASS_TITLE, "Account setup - Password", "Настройка учётной записи - Пароль", "Налаштування облікового запису - Пароль") \
    X(UI_SETUP_PASS_PROMPT, "Account / administrator password:", "Пароль учётной записи / администратора:", "Пароль облікового запису / адміністратора:") \
    X(UI_SETUP_PASS_HINT, "The password is stored as a salted hash.", "Пароль хранится в виде хеша с солью.", "Пароль зберігається у вигляді хешу з сіллю.") \
    X(UI_SETUP_PASS_EMPTY, "Password cannot be empty.", "Пароль не может быть пустым.", "Пароль не може бути порожнім.") \
    X(UI_SETUP_CONFIRM_TITLE, "Account setup - Confirm password", "Настройка учётной записи - Подтверждение пароля", "Налаштування облікового запису - Підтвердження пароля") \
    X(UI_SETUP_CONFIRM_PROMPT, "Confirm password:", "Подтвердите пароль:", "Підтвердьте пароль:") \
    X(UI_SETUP_CONFIRM_HINT, "Re-enter the same password.", "Введите тот же пароль ещё раз.", "Введіть той самий пароль ще раз.") \
    X(UI_SETUP_PASS_MISMATCH, "Passwords do not match. Enter them again.", "Пароли не совпадают. Введите их снова.", "Паролі не збігаються. Введіть їх знову.") \
    X(UI_SETUP_PASS_VERIFY_FAIL, "Password verification failed internally. Please enter it again.", "Внутренняя проверка пароля не прошла. Введите пароль снова.", "Внутрішня перевірка пароля не пройшла. Введіть пароль знову.") \
    X(UI_SETUP_LOGIN_TITLE, "Account setup - Startup login", "Настройка учётной записи - Вход при запуске", "Налаштування облікового запису - Вхід при запуску") \
    X(UI_SETUP_LOGIN_QUESTION, "Require the account password every time NwOS starts?", "Требовать пароль при каждом запуске NwOS?", "Вимагати пароль при кожному запуску NwOS?") \
    X(UI_SETUP_LOGIN_YES, "Y  Require login (recommended)", "Y  Требовать вход (рекомендуется)", "Y  Вимагати вхід (рекомендовано)") \
    X(UI_SETUP_LOGIN_NO, "N  Boot directly to the shell", "N  Загружать сразу в оболочку", "N  Завантажувати одразу в оболонку") \
    X(UI_SETUP_LOGIN_KEY, "Press Y or N   Esc: cancel installation", "Нажмите Y или N   Esc: отмена установки", "Натисніть Y або N   Esc: скасувати встановлення") \
    X(UI_SETUP_CONFIGURE, "Configure the account used by the installed system.", "Настройте учётную запись установленной системы.", "Налаштуйте обліковий запис встановленої системи.") \
    X(UI_SETUP_FIELD_HINT, "Type to enter   Backspace: delete   Enter: continue   Esc: cancel", "Ввод   Backspace: удалить   Enter: продолжить   Esc: отмена", "Ввід   Backspace: видалити   Enter: продовжити   Esc: скасувати") \
    X(UI_SETUP_SECRET_NOTE, "Password characters are never displayed.", "Символы пароля не отображаются.", "Символи пароля не відображаються.") \
    X(UI_SETUP_ERROR_TITLE, "Account setup - Invalid value", "Настройка учётной записи - Неверное значение", "Налаштування облікового запису - Некоректне значення") \
    X(UI_SETUP_ERROR_RETRY, "Press any key to try again.", "Нажмите любую клавишу, чтобы повторить.", "Натисніть будь-яку клавішу, щоб повторити.") \
    X(UI_SETUP_COMPLETE_TITLE, "Account setup complete", "Настройка учётной записи завершена", "Налаштування облікового запису завершено") \
    X(UI_SETUP_LABEL_HOST, "Hostname:", "Имя хоста:", "Ім'я хоста:") \
    X(UI_SETUP_LABEL_USER, "Username:", "Имя пользователя:", "Ім'я користувача:") \
    X(UI_SETUP_LABEL_PROMPT, "Shell prompt:", "Приглашение оболочки:", "Запит оболонки:") \
    X(UI_SETUP_LABEL_LOGIN, "Startup login:", "Вход при запуске:", "Вхід при запуску:") \
    X(UI_SETUP_ENABLED, "Enabled", "Включено", "Увімкнено") \
    X(UI_SETUP_DISABLED, "Disabled", "Отключено", "Вимкнено") \
    X(UI_SETUP_CONTINUE_DISK, "Press any key to continue to disk selection.", "Нажмите любую клавишу для выбора диска.", "Натисніть будь-яку клавішу для вибору диска.") \
    X(UI_PART_SIZE_TITLE, "NwOS partition size", "Размер раздела NwOS", "Розмір розділу NwOS") \
    X(UI_PART_SIZE_DESC, "Choose how much of the selected free region NwOS may use.", "Выберите, какую часть свободной области использовать для NwOS.", "Виберіть, яку частину вільної області використати для NwOS.") \
    X(UI_PART_SIZE_MIN, "Minimum: 2 MiB. Maximum available:", "Минимум: 2 МиБ. Максимум:", "Мінімум: 2 МіБ. Максимум:") \
    X(UI_PART_SIZE_MIB, "MiB", "МиБ", "МіБ") \
    X(UI_PART_SIZE_HINT, "Type a size in MiB. Leave empty to use all available space.", "Введите размер в МиБ. Пусто — использовать всё место.", "Введіть розмір у МіБ. Порожньо — використати весь простір.") \
    X(UI_PART_SIZE_INVALID, "Invalid size. Enter a whole number within the shown range.", "Некорректный размер. Целое число в указанном диапазоне.", "Некоректний розмір. Ціле число в зазначеному діапазоні.") \
    X(UI_PART_SIZE_KEY, "Enter: accept   Backspace: delete   Esc: cancel", "Enter: принять   Backspace: удалить   Esc: отмена", "Enter: прийняти   Backspace: видалити   Esc: скасувати") \
    X(UI_FREE_REGION_TITLE, "Manual partition selection", "Ручной выбор раздела", "Ручний вибір розділу") \
    X(UI_FREE_REGION_DESC, "Choose an unallocated MBR region. Existing partitions are untouched.", "Выберите неразмеченную область MBR. Существующие разделы не меняются.", "Виберіть нерозподілену область MBR. Наявні розділи не змінюються.") \
    X(UI_FREE_REGION_NOTE, "Choose a size after selecting this free region; unused space stays free.", "После выбора области укажите размер; остаток останется свободным.", "Після вибору області вкажіть розмір; решта залишиться вільною.") \
    X(UI_START_LBA, "Start LBA ", "Начало LBA ", "Початок LBA ") \
    X(UI_FREE_LABEL, "  |  free: ", "  |  свободно: ", "  |  вільно: ") \
    X(UI_TYPED_WORD_KEY, "Type the word exactly   Enter: confirm   Esc: cancel", "Введите слово точно   Enter: подтвердить   Esc: отмена", "Введіть слово точно   Enter: підтвердити   Esc: скасувати") \
    X(UI_FINAL_CONFIRM_TITLE, "Final confirmation", "Финальное подтверждение", "Фінальне підтвердження") \
    X(UI_FINAL_CONFIRM_L1, "NwOS will create one partition in the selected free region.", "NwOS создаст один раздел в выбранной области.", "NwOS створить один розділ у вибраній області.") \
    X(UI_FINAL_CONFIRM_L2, "No existing partition will be formatted or moved.", "Существующие разделы не форматируются и не перемещаются.", "Наявні розділи не форматуються і не переміщуються.") \
    X(UI_FINAL_CONFIRM_PROMPT, "To continue, type INSTALL exactly:", "Для продолжения введите INSTALL:", "Для продовження введіть INSTALL:") \
    X(UI_FINAL_CONFIRM_KEY, "Enter: confirm   Backspace: delete   Esc: cancel", "Enter: подтвердить   Backspace: удалить   Esc: отмена", "Enter: підтвердити   Backspace: видалити   Esc: скасувати") \
    X(UI_INSTALL_ERROR_TITLE, "Setup Error", "Ошибка установки", "Помилка встановлення") \
    X(UI_NO_DISKS, "No ATA disks were detected.", "ATA-диски не обнаружены.", "ATA-диски не виявлено.") \
    X(UI_ADD_DISK, "Add one in QEMU, for example:", "Например, добавьте в QEMU:", "Наприклад, додайте в QEMU:") \
    X(UI_STEP_DISK, "Step 1/3 - Select target disk", "Шаг 1/3 - Выберите целевой диск", "Крок 1/3 - Виберіть цільовий диск") \
    X(UI_DETECTED_DISKS, "Detected disks (arrows select, Enter confirms):", "Обнаруженные диски (стрелки - выбор, Enter - подтверждение):", "Виявлені диски (стрілки - вибір, Enter - підтвердження):") \
    X(UI_EXISTING_FOUND, "Existing NwOS installation found", "Найдена существующая установка NwOS", "Знайдено наявну установку NwOS") \
    X(UI_UPDATE_KEEP, "Update existing NwOS (keep files and settings)", "Обновить NwOS (сохранить файлы и настройки)", "Оновити NwOS (зберегти файли та налаштування)") \
    X(UI_FRESH_INSTALL, "Fresh installation (choose disk usage)", "Новая установка (выбрать использование диска)", "Нова установка (вибрати використання диска)") \
    X(UI_UPDATE_TITLE, "Update existing NwOS", "Обновление NwOS", "Оновлення NwOS") \
    X(UI_UPDATE_COMPLETE, "NwOS update complete", "Обновление NwOS завершено", "Оновлення NwOS завершено") \
    X(UI_STEP_USAGE, "Step 2/4 - Choose disk usage", "Шаг 2/4 - Использование диска", "Крок 2/4 - Використання диска") \
    X(UI_FREE_SPACE, "Use free space (existing partitions preserved)", "Использовать свободное место (разделы сохранены)", "Використати вільне місце (розділи збережено)") \
    X(UI_WHOLE_DISK, "Use whole disk (existing partitions removed)", "Использовать весь диск (разделы удалены)", "Використати весь диск (розділи видалено)") \
    X(UI_DISK_TOO_SMALL, "Disk is too small", "Диск слишком мал", "Диск занадто малий") \
    X(UI_NOT_ENOUGH_SLOTS, "Not enough MBR partition slots", "Недостаточно слотов разделов MBR", "Недостатньо слотів розділів MBR") \
    X(UI_STEP_REGION, "Step 3/4 - Select free region", "Шаг 3/4 - Выберите свободную область", "Крок 3/4 - Виберіть вільну область") \
    X(UI_REGION_HAS_DATA, "Selected free region contains data", "Выбранная область содержит данные", "Вибрана область містить дані") \
    X(UI_STEP_REVIEW, "Step 4/4 - Review installation", "Шаг 4/4 - Проверка параметров", "Крок 4/4 - Перевірка параметрів") \
    X(UI_REVIEW_TARGET, "Target disk:", "Целевой диск:", "Цільовий диск:") \
    X(UI_REVIEW_EFI_START, "EFI partition start LBA:", "Начало EFI-раздела LBA:", "Початок EFI-розділу LBA:") \
    X(UI_REVIEW_EFI_SIZE, "EFI partition size:", "Размер EFI-раздела:", "Розмір EFI-розділу:") \
    X(UI_REVIEW_NWFS_START, "NwOS partition start LBA:", "Начало раздела NwOS LBA:", "Початок розділу NwOS LBA:") \
    X(UI_REVIEW_NWFS_SIZE, "NwFS size:", "Размер NwFS:", "Розмір NwFS:") \
    X(UI_REVIEW_SAFE, "No existing partition will be formatted or moved.", "Существующие разделы не форматируются и не перемещаются.", "Наявні розділи не форматуються і не переміщуються.") \
    X(UI_REVIEW_DESTRUCTIVE, "Whole-disk mode will replace the partition table.", "Режим всего диска заменит таблицу разделов.", "Режим усього диска замінить таблицю розділів.") \
    X(UI_INSTALLING, "Installing NwOS", "Установка NwOS", "Встановлення NwOS") \
    X(UI_WRITE_EFI, "Writing the standalone EFI boot partition...", "Запись отдельного EFI-загрузочного раздела...", "Запис окремого EFI-завантажувального розділу...") \
    X(UI_INSTALL_FAIL_GENERIC, "Installation failed", "Ошибка установки", "Помилка встановлення") \
    X(UI_INSTALL_COMPLETE, "Installation complete", "Установка завершена", "Встановлення завершено") \
    X(UI_KERNEL_SAVED, "Kernel saved as /sys/kernel.elf on the NwFS partition.", "Ядро сохранено как /sys/kernel.elf на разделе NwFS.", "Ядро збережено як /sys/kernel.elf на розділі NwFS.") \
    X(UI_PRESERVED_DATA, "Existing files and settings were preserved.", "Существующие файлы и настройки сохранены.", "Наявні файли та налаштування збережено.") \
    X(UI_BOOT_SUPPORT, "The installed system can now boot from disk.", "Установленная система может загружаться с диска.", "Встановлена система може завантажуватися з диска.") \
    X(UI_REMOVE_ISO, "Remove the ISO and reboot to start the installed system.", "Извлеките ISO и перезагрузитесь для запуска системы.", "Вийміть ISO і перезавантажтесь для запуску системи.") \
    X(UI_INSTALL_CANCELLED, "Installation cancelled. The system keeps running.", "Установка отменена. Система продолжает работать.", "Встановлення скасовано. Система продовжує працювати.") \
    X(UI_WELCOME, "Welcome to", "Добро пожаловать в", "Ласкаво просимо до") \
    X(UI_SHUTDOWN_HINT, "Alt + R to shutdown\n", "Alt + R - выключение\n", "Alt + R - вимкнення\n") \
    X(UI_TYPE_HELP, "Type 'help' for commands.", "Введите 'help' для списка команд.", "Введіть 'help' для списку команд.") \
    X(UI_LOGIN_LABEL, " login: ", " вход: ", " вхід: ") \
    X(UI_PASSWORD_LABEL, "Password: ", "Пароль: ", "Пароль: ") \
    X(UI_LOGIN_NO_PASSWORD, "Login is enabled but no account password is configured.\n", "Вход включён, но пароль учётной записи не задан.\n", "Вхід увімкнено, але пароль облікового запису не задано.\n") \
    X(UI_LOGIN_SUCCESS, "Login successful.\n", "Вход выполнен.\n", "Вхід виконано.\n") \
    X(UI_LOGIN_INCORRECT, "Login incorrect.\n", "Неверный вход.\n", "Некоректний вхід.\n") \
    X(UI_LOGIN_LOCKED, "Too many failed login attempts. Reboot to try again.\n", "Слишком много неудачных попыток. Перезагрузитесь.\n", "Занадто багато невдалих спроб. Перезавантажтесь.\n") \
    X(UI_HELP_TITLE, "Commands:\n", "Команды:\n", "Команди:\n") \
    X(UI_HELP_MORE, "--- MORE --- (ENTER: line, SPACE: page, ESC: quit)\n", "--- ДАЛЕЕ --- (ENTER: строка, SPACE: страница, ESC: выход)\n", "--- ДАЛІ --- (ENTER: рядок, SPACE: сторінка, ESC: вихід)\n") \
    X(UI_HELP_CONTINUED, "--- continued ---\n", "--- продолжение ---\n", "--- продовження ---\n") \
    X(UI_HELP_TAIL, "\nType 'more' for additional commands.\n", "\nВведите 'more' для дополнительных команд.\n", "\nВведіть 'more' для додаткових команд.\n") \
    X(UI_SETTINGS_TITLE, "\n=== SETTINGS ===\n\n", "\n=== НАСТРОЙКИ ===\n\n", "\n=== НАЛАШТУВАННЯ ===\n\n") \
    X(UI_SETTINGS_USER, "user        = ", "пользователь = ", "користувач   = ") \
    X(UI_SETTINGS_OS, "os          = ", "ОС          = ", "ОС          = ") \
    X(UI_SETTINGS_VERSION, "version     = ", "версия      = ", "версія      = ") \
    X(UI_SETTINGS_PROMPT, "prompt      = ", "приглашение = ", "запит       = ") \
    X(UI_SETTINGS_PROMPT_COLOR, "prompt_color= ", "цвет запроса= ", "колір запиту= ") \
    X(UI_SETTINGS_COLOR, "color       = ", "цвет        = ", "колір       = ") \
    X(UI_SETTINGS_HELP_COLOR, "help_color  = ", "цвет справки= ", "колір довідки= ") \
    X(UI_SETTINGS_DISK, "disk        = ", "диск        = ", "диск        = ") \
    X(UI_SETTINGS_HOSTNAME, "hostname    = ", "имя хоста   = ", "ім'я хоста  = ") \
    X(UI_SETTINGS_LANGUAGE, "language    = ", "язык        = ", "мова        = ") \
    X(UI_DLG_INPUT, "Input", "Ввод", "Ввід") \
    X(UI_DLG_ENTER_NAME, "Enter a name:", "Введите имя:", "Введіть ім'я:") \
    X(UI_DLG_OK, "Enter = OK    Esc = Cancel", "Enter = ОК    Esc = Отмена", "Enter = ОК    Esc = Скасувати") \
    X(UI_DLG_CONFIRM, "Confirm", "Подтверждение", "Підтвердження") \
    X(UI_DLG_YES, "Yes", "Да", "Так") \
    X(UI_DLG_NO, "No", "Нет", "Ні") \
    X(UI_DLG_YESNO, "Y / Enter = Yes    N / Esc = No", "Y / Enter = Да    N / Esc = Нет", "Y / Enter = Так    N / Esc = Ні") \
    X(UI_DLG_CLOSE, "Enter / Esc = Close", "Enter / Esc = Закрыть", "Enter / Esc = Закрити") \
    X(UI_DLG_PROPERTIES, "Properties", "Свойства", "Властивості") \
    X(UI_DLG_FOLDER, "Folder", "Папка", "Папка") \
    X(UI_DLG_FILE, "File", "Файл", "Файл") \
    X(UI_DLG_BYTES, " bytes", " байт", " байт") \
    X(UI_GTERM_RUNNING, "Running", "Выполняется", "Виконується") \
    X(UI_GTERM_STOP_HINT, "Ctrl+C stops the program", "Ctrl+C останавливает программу", "Ctrl+C зупиняє програму") \
    X(UI_GTERM_OUTPUT_HINT, "Output is shown in this terminal window.", "Вывод показан в этом окне терминала.", "Виводиться у цьому вікні термінала.") \
    X(UI_GTERM_BANNER1, "NwOS terminal - every console command work here.\n", "Терминал NwOS - здесь работают все команды консоли.\n", "Термінал NwOS - тут працюють усі команди консолі.\n") \
    X(UI_GTERM_BANNER2, "type help. PgUp/PgDn scroll, Up/Down history\n", "Введите help. PgUp/PgDn - прокрутка, Up/Down - история\n", "Введіть help. PgUp/PgDn - прокрутка, Up/Down - історія\n") \
    X(UI_GTERM_BANNER3, "copyright (c) 2026-2027 User0140155\n\n", "copyright (c) 2026-2027 User0140155\n\n", "copyright (c) 2026-2027 User0140155\n\n") \
    X(UI_GTERM_STARTED, "\n[program finished]\n", "\n[программа завершена]\n", "\n[програму завершено]\n") \
    X(UI_GTERM_STOPPED, "\n[stopped by Ctrl+C]\n", "\n[остановлено Ctrl+C]\n", "\n[зупинено Ctrl+C]\n") \
    X(UI_GTERM_USAGE, "Usage: run <file.nwo>\n", "Использование: run <file.nwo>\n", "Використання: run <file.nwo>\n") \
    X(UI_GTERM_BUSY, "The GUI is already running.\n", "Графический интерфейс уже запущен.\n", "Графічний інтерфейс уже запущено.\n") \
    X(UI_UNKNOWN_PREFIX, "Unknown command: '", "Неизвестная команда: '", "Невідома команда: '") \
    X(UI_UNKNOWN_COMMAND, ". Type 'help'.\n", ". Введите 'help'.\n", ". Введіть 'help'.\n") \
    X(UI_USAGE, "Usage: ", "Использование: ", "Використання: ") \
    X(UI_I_PRESS_RETURN, "Press any key to return.", "Нажмите любую клавишу для возврата.", "Натисніть будь-яку клавішу для повернення.") \
    X(UI_I_EXISTING_FS, "An NwOS filesystem already exists on this disk.", "На этом диске уже существует файловая система NwOS.", "На цьому диску вже існує файлова система NwOS.") \
    X(UI_I_UPDATE_SEL, "> Update existing NwOS (keep files and settings)", "> Обновить NwOS (сохранить файлы и настройки)", "> Оновити NwOS (зберегти файли та налаштування)") \
    X(UI_I_UPDATE_UNSEL, "  Update existing NwOS (keep files and settings)", "  Обновить NwOS (сохранить файлы и настройки)", "  Оновити NwOS (зберегти файли та налаштування)") \
    X(UI_I_FRESH_SEL, "> Fresh installation (choose disk usage)", "> Новая установка (выбрать использование диска)", "> Нова установка (вибрати використання диска)") \
    X(UI_I_FRESH_UNSEL, "  Fresh installation (choose disk usage)", "  Новая установка (выбрать использование диска)", "  Нова установка (вибрати використання диска)") \
    X(UI_I_NEXT_SCREEN, "You will choose free space or whole disk on the next screen.", "На следующем экране вы выберете свободное место или весь диск.", "Наступного екрану ви виберете вільне місце або весь диск.") \
    X(UI_I_WHOLE_DELETE, "Whole-disk mode permanently deletes existing files.", "Режим всего диска безвозвратно удаляет существующие файлы.", "Режим усього диска назавжди видаляє наявні файли.") \
    X(UI_I_IMAGE_FAIL, "Installer image is incomplete", "Образ установщика неполный", "Образ інсталятора неповний") \
    X(UI_I_IMAGE_L1, "The ISO is missing a required kernel or EFI image payload.", "В ISO отсутствует необходимое ядро или EFI-образ.", "У ISO відсутнє необхідне ядро або EFI-образ.") \
    X(UI_I_IMAGE_L2, "Rebuild the ISO with the updated Makefile and boot it again.", "Пересоберите ISO с обновлённым Makefile и загрузитесь снова.", "Перезберіть ISO з оновленим Makefile і завантажтесь знову.") \
    X(UI_I_NO_SECTORS, "No target-disk sectors were written. Press any key.", "Секторы целевого диска не были записаны. Нажмите любую клавишу.", "Сектори цільового диска не були записані. Натисніть будь-яку клавішу.") \
    X(UI_I_NWFS_BAD, "Existing NwFS is not readable", "Существующий NwFS не читается", "Наявний NwFS не читається") \
    X(UI_I_NWFS_BAD_L1, "The existing system partition failed validation.", "Проверка существующего системного раздела не прошла.", "Перевірка наявного системного розділу не пройшла.") \
    X(UI_I_NWFS_BAD_L2, "Nothing was formatted or overwritten.", "Ничего не форматировалось и не перезаписывалось.", "Нічого не форматувалося і не перезаписувалося.") \
    X(UI_I_EFI_BAD, "Existing EFI partition cannot be updated safely", "Нельзя безопасно обновить существующий EFI-раздел", "Не можна безпечно оновити наявний EFI-розділ") \
    X(UI_I_EFI_BAD_L1, "A managed NWOSBOOT FAT16 EFI partition was not found,", "Управляемый FAT16-раздел NWOSBOOT не найден,", "Керований FAT16-розділ NWOSBOOT не знайдено,") \
    X(UI_I_EFI_BAD_L2, "or its allocated kernel file is too small for this kernel.", "или выделенный файл ядра слишком мал для этого ядра.", "або виділений файл ядра занадто малий для цього ядра.") \
    X(UI_I_EFI_BAD_L3, "No files were changed. Do not format the existing NwFS.", "Файлы не изменялись. Не форматируйте существующий NwFS.", "Файли не змінено. Не форматуйте наявний NwFS.") \
    X(UI_I_UPDATE_L1, "The existing NwFS partition will not be formatted.", "Существующий раздел NwFS не будет форматироваться.", "Наявний розділ NwFS не буде форматовано.") \
    X(UI_I_UPDATE_L2, "Only /sys/kernel.elf and EFI /BOOT/KERNEL.ELF will be replaced.", "Будут заменены только /sys/kernel.elf и EFI /BOOT/KERNEL.ELF.", "Буде замінено лише /sys/kernel.elf та EFI /BOOT/KERNEL.ELF.") \
    X(UI_I_UPDATE_L3, "Other NwFS files, configs, apps and EFI files will be preserved.", "Другие файлы NwFS, настройки, программы и EFI-файлы будут сохранены.", "Інші файли NwFS, налаштування, програми та EFI-файли буде збережено.") \
    X(UI_I_UPDATE_L4, "The installer will not create another partition.", "Установщик не создаст ещё один раздел.", "Інсталятор не створить ще один розділ.") \
    X(UI_I_KEY_TYPED, "Enter: continue to typed confirmation   Esc: cancel", "Enter: перейти к подтверждению   Esc: отмена", "Enter: перейти до підтвердження   Esc: скасувати") \
    X(UI_I_EFI_UPDATE_FAIL, "EFI kernel update failed", "Не удалось обновить EFI-ядро", "Не вдалося оновити EFI-ядро") \
    X(UI_I_EFI_UPDATE_FAIL_L1, "The EFI kernel could not be written and verified.", "Не удалось записать и проверить EFI-ядро.", "Не вдалося записати та перевірити EFI-ядро.") \
    X(UI_I_EFI_UPDATE_FAIL_L2, "Other EFI files and the NwFS configuration were not changed.", "Другие EFI-файлы и конфигурация NwFS не изменялись.", "Інші EFI-файли та конфігурація NwFS не змінювалися.") \
    X(UI_I_NWFS_UPDATE_FAIL, "NwFS kernel update failed", "Не удалось обновить ядро на NwFS", "Не вдалося оновити ядро на NwFS") \
    X(UI_I_NWFS_UPDATE_FAIL_L1, "EFI kernel was updated, but /sys/kernel.elf could not be verified.", "EFI-ядро обновлено, но /sys/kernel.elf не удалось проверить.", "EFI-ядро оновлено, але /sys/kernel.elf не вдалося перевірити.") \
    X(UI_I_NWFS_UPDATE_FAIL_L2, "No NwFS config, app or user file was intentionally removed.", "Настройки, программы и пользовательские файлы NwFS не удалялись намеренно.", "Налаштування, програми та файли користувача NwFS не видалялися навмисно.") \
    X(UI_I_UPDATED_L1, "Both kernel copies were updated successfully.", "Обе копии ядра успешно обновлены.", "Обидві копії ядра успішно оновлено.") \
    X(UI_I_UPDATED_L2, "NwFS settings, user files, apps and other EFI files were preserved.", "Настройки NwFS, файлы пользователя, программы и другие EFI-файлы сохранены.", "Налаштування NwFS, файли користувача, програми та інші EFI-файли збережено.") \
    X(UI_I_UPDATED_L3, "No partition table or filesystem was reformatted.", "Таблица разделов и файловые системы не переформатировались.", "Таблицю розділів і файлові системи не переформатовано.") \
    X(UI_I_USAGE_Q, "How much of this physical disk should NwOS use?", "Сколько места на этом физическом диске использовать для NwOS?", "Скільки місця на цьому фізичному диску використати для NwOS?") \
    X(UI_I_FREEPART_SEL, "> Use only a free part of the disk", "> Использовать только свободную часть диска", "> Використати лише вільну частину диска") \
    X(UI_I_FREEPART_UNSEL, "  Use only a free part of the disk", "  Использовать только свободную часть диска", "  Використати лише вільну частину диска") \
    X(UI_I_FREEPART_DESC, "Keep other partitions and their files untouched.", "Другие разделы и их файлы останутся без изменений.", "Інші розділи та їх файли залишаться без змін.") \
    X(UI_I_WHOLE_SEL, "> Use the whole disk (ERASE ALL DATA)", "> Использовать весь диск (УДАЛИТЬ ВСЕ ДАННЫЕ)", "> Використати весь диск (ВИДАЛИТИ ВСІ ДАНІ)") \
    X(UI_I_WHOLE_UNSEL, "  Use the whole disk (ERASE ALL DATA)", "  Использовать весь диск (УДАЛИТЬ ВСЕ ДАННЫЕ)", "  Використати весь диск (ВИДАЛИТИ ВСІ ДАНІ)") \
    X(UI_I_WHOLE_DESC, "Deletes the old partition table and all existing volumes.", "Удаляет старую таблицу разделов и все существующие тома.", "Видаляє стару таблицю розділів і всі наявні томи.") \
    X(UI_I_TOO_SMALL_L1, "The disk needs room for a 7 MiB EFI partition and at least 2 MiB of NwFS.", "Диск должен вмещать EFI-раздел 7 МиБ и не менее 2 МиБ NwFS.", "Диск має містити EFI-розділ 7 МіБ і щонайменше 2 МіБ NwFS.") \
    X(UI_I_LAYOUT_UNSAFE, "Disk layout is not safe for automatic modification.", "Разметка диска небезопасна для автоматического изменения.", "Розмітку диска небезпечно змінювати автоматично.") \
    X(UI_I_GPT_UNSUPPORTED, "GPT is not supported in part-disk mode. Choose whole disk to replace it.", "GPT не поддерживается в режиме части диска. Выберите весь диск.", "GPT не підтримується в режимі частини диска. Виберіть весь диск.") \
    X(UI_I_NO_MBR_SLOT, "No free MBR primary partition slot is available.", "Нет свободного первичного слота раздела MBR.", "Немає вільного первинного слота розділу MBR.") \
    X(UI_I_NO_REGION, "No free MBR region is large enough for EFI and the minimum NwFS size.", "Нет свободной области MBR, достаточно большой для EFI и минимального NwFS.", "Немає вільної області MBR, достатньо великої для EFI та мінімального NwFS.") \
    X(UI_I_UNPART_DATA, "Unpartitioned disk contains data; refusing to overwrite it.", "Неразмеченный диск содержит данные; отказ от перезаписи.", "Нерозподілений диск містить дані; відмовляємося перезаписати.") \
    X(UI_I_CANNOT_INSTALL, "Cannot safely install on this disk", "Нельзя безопасно установить на этот диск", "Не можна безпечно встановити на цей диск") \
    X(UI_I_CREATE_FREE, "Create free MBR space or restart and choose whole-disk installation.", "Создайте свободное место MBR или перезагрузитесь и выберите весь диск.", "Створіть вільне місце MBR або перезавантажтесь і виберіть весь диск.") \
    X(UI_I_SLOTS_L1, "NwOS needs two free MBR slots: one for EFI and one for NwFS.", "NwOS нужны два свободных слота MBR: для EFI и NwFS.", "NwOS потрібні два вільні слоти MBR: для EFI та NwFS.") \
    X(UI_I_SLOTS_L2, "Choose whole-disk mode to replace the existing partition table.", "Выберите режим всего диска, чтобы заменить таблицу разделов.", "Виберіть режим усього диска, щоб замінити таблицю розділів.") \
    X(UI_I_REGION_CHOOSE, "Choose where NwOS will be installed:", "Выберите, куда установить NwOS:", "Виберіть, куди встановити NwOS:") \
    X(UI_I_AUTO_SEL, "> Automatic - largest free region", "> Автоматически - наибольшая свободная область", "> Автоматично - найбільша вільна область") \
    X(UI_I_AUTO_UNSEL, "  Automatic - largest free region", "  Автоматически - наибольшая свободная область", "  Автоматично - найбільша вільна область") \
    X(UI_I_MANUAL_SEL, "> Manual - choose a free region", "> Вручную - выбрать свободную область", "> Вручно - вибрати вільну область") \
    X(UI_I_MANUAL_UNSEL, "  Manual - choose a free region", "  Вручную - выбрать свободную область", "  Вручно - вибрати вільну область") \
    X(UI_I_REGION_PRESERVE, "Existing partitions and their files will not be changed.", "Существующие разделы и их файлы не будут изменены.", "Наявні розділи та їх файли не буде змінено.") \
    X(UI_I_REGION_SMALLER, "You can choose a smaller NwFS size in the next step.", "На следующем шаге можно выбрать меньший размер NwFS.", "Наступного кроку можна вибрати менший розмір NwFS.") \
    X(UI_I_REGION_NOTBLANK, "The selected EFI/NwFS area is not blank.", "Выбранная область EFI/NwFS не пуста.", "Вибрана область EFI/NwFS не порожня.") \
    X(UI_I_REGION_OTHER, "No target sectors were written. Choose another region.", "Секторы не были записаны. Выберите другую область.", "Сектори не були записані. Виберіть іншу область.") \
    X(UI_I_BLANK_TITLE, "Blank disk confirmation", "Подтверждение пустого диска", "Підтвердження порожнього диска") \
    X(UI_I_BLANK_PROMPT, "No partition table was found. Type BLANK to continue:", "Таблица разделов не найдена. Введите BLANK:", "Таблицю розділів не знайдено. Введіть BLANK:") \
    X(UI_I_REVIEW_UPDATE, "Existing NwFS will be preserved; only kernel.elf is replaced.", "Существующий NwFS будет сохранён; заменяется только kernel.elf.", "Наявний NwFS буде збережено; замінюється лише kernel.elf.") \
    X(UI_I_REVIEW_WARN, "WARNING: ALL existing partitions and files on this disk will be lost.", "ВНИМАНИЕ: ВСЕ разделы и файлы на этом диске будут потеряны.", "УВАГА: УСІ розділи та файли на цьому диску буде втрачено.") \
    X(UI_I_REVIEW_SAFE, "Other partitions, files and configuration will remain untouched.", "Другие разделы, файлы и настройки останутся без изменений.", "Інші розділи, файли та налаштування залишаться без змін.") \
    X(UI_I_ERASE_TITLE, "Whole-disk erase confirmation", "Подтверждение очистки всего диска", "Підтвердження очищення всього диска") \
    X(UI_I_ERASE_PROMPT, "This permanently replaces the partition table. Type ERASE to continue:", "Это безвозвратно заменит таблицу разделов. Введите ERASE:", "Це назавжди замінить таблицю розділів. Введіть ERASE:") \
    X(UI_I_INSTALL_PRESERVE, "Existing NwFS data and settings are preserved.", "Данные и настройки существующего NwFS сохраняются.", "Дані та налаштування наявного NwFS зберігаються.") \
    X(UI_I_INSTALL_REPLACE, "Replacing the disk layout and using its remaining capacity.", "Замена разметки диска и использование оставшегося места.", "Заміна розмітки диска та використання решти місця.") \
    X(UI_I_INSTALL_FREE, "Creating NwFS in the selected free region.", "Создание NwFS в выбранной свободной области.", "Створення NwFS у вибраній вільній області.") \
    X(UI_I_METADATA_FAIL, "Disk metadata cleanup failed", "Не удалось очистить метаданные диска", "Не вдалося очистити метадані диска") \
    X(UI_I_METADATA_FAIL_L1, "Could not clear old GPT metadata. Installation stopped.", "Не удалось очистить старые метаданные GPT. Установка остановлена.", "Не вдалося очистити старі метадані GPT. Встановлення зупинено.") \
    X(UI_I_EFI_WRITE_FAIL, "EFI image write failed", "Не удалось записать EFI-образ", "Не вдалося записати EFI-образ") \
    X(UI_I_EFI_WRITE_FAIL_L1, "The EFI image could not be written and verified.", "Не удалось записать и проверить EFI-образ.", "Не вдалося записати та перевірити EFI-образ.") \
    X(UI_I_EFI_WRITE_FAIL_L2, "The NwFS partition was not formatted.", "Раздел NwFS не был форматирован.", "Розділ NwFS не було форматовано.") \
    X(UI_I_MBR_FAIL, "Partition table write failed", "Не удалось записать таблицу разделов", "Не вдалося записати таблицю розділів") \
    X(UI_I_MBR_FAIL_L1, "Could not register the EFI/NwOS partition(s).", "Не удалось зарегистрировать разделы EFI/NwOS.", "Не вдалося зареєструвати розділи EFI/NwOS.") \
    X(UI_I_MBR_FAIL_L2, "The old partition entries were not intentionally removed.", "Старые записи разделов не удалялись намеренно.", "Старі записи розділів не видалялися навмисно.") \
    X(UI_I_FS_FAIL, "Filesystem verification failed", "Проверка файловой системы не прошла", "Перевірка файлової системи не пройшла") \
    X(UI_I_FS_FAIL_L1, "The new NwFS partition could not be initialized.", "Не удалось инициализировать новый раздел NwFS.", "Не вдалося ініціалізувати новий розділ NwFS.") \
    X(UI_I_FS_FAIL_L2, "The EFI boot partition was created, but NwOS is not installed.", "EFI-раздел создан, но NwOS не установлена.", "EFI-розділ створено, але NwOS не встановлено.") \
    X(UI_I_KERNEL_FAIL, "Kernel installation failed", "Ошибка установки ядра", "Помилка встановлення ядра") \
    X(UI_I_KERNEL_FAIL_L1, "Could not save and verify /sys/kernel.elf on NwFS.", "Не удалось сохранить и проверить /sys/kernel.elf на NwFS.", "Не вдалося зберегти та перевірити /sys/kernel.elf на NwFS.") \
    X(UI_I_KERNEL_FAIL_L2, "Other existing NwFS files were not deliberately changed.", "Другие существующие файлы NwFS не изменялись намеренно.", "Інші наявні файли NwFS не змінювалися навмисно.") \
    X(UI_I_VERIFY_FAIL, "Installation verification failed", "Проверка установки не прошла", "Перевірка встановлення не пройшла") \
    X(UI_I_VERIFY_FAIL_L1, "The account settings could not be read back from disk.", "Не удалось прочитать настройки учётной записи с диска.", "Не вдалося прочитати налаштування облікового запису з диска.") \
    X(UI_I_VERIFY_FAIL_L2, "Do not assume the password was saved correctly.", "Не считайте, что пароль сохранён правильно.", "Не вважайте, що пароль збережено правильно.") \
    X(UI_I_VERIFY_FAIL_KEY, "Press any key to return without rebooting.", "Нажмите любую клавишу для возврата без перезагрузки.", "Натисніть будь-яку клавішу для повернення без перезавантаження.") \
    X(UI_I_DONE_UPDATE, "NwOS boot files were updated successfully.", "Загрузочные файлы NwOS успешно обновлены.", "Завантажувальні файли NwOS успішно оновлено.") \
    X(UI_I_DONE_INSTALL, "NwOS was installed successfully.", "NwOS успешно установлена.", "NwOS успішно встановлено.") \
    X(UI_I_DONE_PRESERVED, "Existing configs, apps and user files were preserved.", "Существующие настройки, программы и файлы пользователя сохранены.", "Наявні налаштування, програми та файли користувача збережено.") \
    X(UI_I_DONE_WHOLE, "The NwFS partition uses the rest of the physical disk.", "Раздел NwFS использует остаток физического диска.", "Розділ NwFS використовує решту фізичного диска.") \
    X(UI_I_DONE_FREE, "A separate FAT EFI boot partition was created.", "Создан отдельный FAT EFI-загрузочный раздел.", "Створено окремий FAT EFI-завантажувальний розділ.") \
    X(UI_I_BOOT_BIOS, "Boot support: Legacy BIOS + UEFI.", "Поддержка загрузки: Legacy BIOS + UEFI.", "Підтримка завантаження: Legacy BIOS + UEFI.") \
    X(UI_I_BOOT_UEFI, "Boot support: UEFI (enable EFI in VirtualBox settings).", "Поддержка загрузки: UEFI (включите EFI в настройках VirtualBox).", "Підтримка завантаження: UEFI (увімкніть EFI в налаштуваннях VirtualBox).") \
    X(UI_I_DONE_KEY, "Press any key to return to the boot menu.", "Нажмите любую клавишу для возврата в меню загрузки.", "Натисніть будь-яку клавішу для повернення до меню завантаження.") \
    X(UI_FREE_REGION_KEY, "Up/Down: select   Enter: choose   Esc: cancel", "Вверх/Вниз: выбор   Enter: выбрать   Esc: отмена", "Вгору/Вниз: вибір   Enter: вибрати   Esc: скасувати") \
    X(UI_I_NO_SECTORS_GENERIC, "No disk sectors were written. Press any key.", "Секторы диска не были записаны. Нажмите любую клавишу.", "Сектори диска не були записані. Натисніть будь-яку клавішу.") \
    X(UI_I_LAYOUT_SIZE_INVALID, "Invalid NwFS layout size; refusing to install.\n", "Некорректный размер раздела NwFS; установка отменена.\n", "Некоректний розмір розділу NwFS; встановлення скасовано.\n") \
    X(UI_BOOT_STARTING, "Starting the system...", "Запуск системы...", "Запуск системи...") \
    X(UI_BOOT_STARTING_OS, "Starting NwOS...\n", "Запуск NwOS...\n", "Запуск NwOS...\n") \
    X(UI_BOOT_KERNEL_STARTED, "Kernel Started!\n", "Ядро запущено!\n", "Ядро запущено!\n") \
    X(UI_BOOT_CLEARING, "Clearing..\n", "Очистка..\n", "Очищення..\n") \
    X(UI_GTERM_REFUSED, "Refused.", "Отказано.", "Відмовлено.") \
    X(UI_INSTALL_VERIFIED, "Installation verified and detected.\n", "Установка проверена и обнаружена.\n", "Встановлення перевірено та виявлено.\n") \
    X(UI_INSTALL_NOT_DETECTED, "Install finished, but the boot scan cannot detect the new filesystem.\n", "Установка завершена, но загрузчик не обнаружил новую файловую систему.\n", "Встановлення завершено, але завантажувальне сканування не виявило нову файлову систему.\n") \
    X(UI_INSTALL_CANCELLED_POST, "Installation cancelled. The system keeps running.\n", "Установка отменена. Система продолжает работать.\n", "Встановлення скасовано. Система продовжує працювати.\n")

#define NWOS_UI_ENUM(id, en, ru, uk) id,
typedef enum {
    NWOS_UI_STRINGS(NWOS_UI_ENUM)
    UI_STR_COUNT
} ui_string_id_t;

void ui_lang_set(const char* code);
void ui_lang_set_index(int index);
int ui_lang_index(void);
const char* ui_str(ui_string_id_t id);

#endif
