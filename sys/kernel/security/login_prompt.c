#include "nwos_internal.h"

int login_prompt(void)
{
    if (!cfg_require_login)
        return 1;

    if (!root_password_is_set())
    {
        print_error(ui_str(UI_LOGIN_NO_PASSWORD));
        return 0;
    }

    for (int attempt = 0; attempt < 3; ++attempt)
    {
        char username[32] = {0};
        char password[64] = {0};
        int valid = 0;

        print("\n" OS_NAME);
        print(ui_str(UI_LOGIN_LABEL));
        read_line(username, sizeof(username));
        if (strcmp(username, cfg_user) == 0)
        {
            print(ui_str(UI_PASSWORD_LABEL));
            if (read_password(password, sizeof(password)) > 0)
                valid = verify_root_password(password);
        }

        wipe_secret(password, sizeof(password));
        wipe_secret(username, sizeof(username));

        if (valid)
        {
            print_success(ui_str(UI_LOGIN_SUCCESS));
            return 1;
        }

        print_error(ui_str(UI_LOGIN_INCORRECT));
        sleep(750);
    }

    print_error(ui_str(UI_LOGIN_LOCKED));
    return 0;
}
