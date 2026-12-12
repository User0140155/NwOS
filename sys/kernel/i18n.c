#include "nwos_internal.h"

char cfg_lang[UI_LANG_MAX] = "en";

#define NWOS_UI_TEXT(id, en, ru, uk) en,
#define NWOS_UI_TEXT_RU(id, en, ru, uk) ru,
#define NWOS_UI_TEXT_UK(id, en, ru, uk) uk,

static const char* const ui_text[3][UI_STR_COUNT] = {
    { NWOS_UI_STRINGS(NWOS_UI_TEXT) },
    { NWOS_UI_STRINGS(NWOS_UI_TEXT_RU) },
    { NWOS_UI_STRINGS(NWOS_UI_TEXT_UK) },
};

void ui_lang_set(const char* code)
{
    if (code == 0) return;

    if (strcmp(code, "ru") == 0 || strcmp(code, "rus") == 0 ||
        strcmp(code, "russian") == 0 || strcmp(code, "ru_RU") == 0)
        cfg_strcpy(cfg_lang, "ru", sizeof(cfg_lang));
    else if (strcmp(code, "uk") == 0 || strcmp(code, "ua") == 0 ||
             strcmp(code, "ukrainian") == 0 || strcmp(code, "uk_UA") == 0)
        cfg_strcpy(cfg_lang, "uk", sizeof(cfg_lang));
    else
        cfg_strcpy(cfg_lang, "en", sizeof(cfg_lang));
}

void ui_lang_set_index(int index)
{
    if (index == 1)
        cfg_strcpy(cfg_lang, "ru", sizeof(cfg_lang));
    else if (index == 2)
        cfg_strcpy(cfg_lang, "uk", sizeof(cfg_lang));
    else
        cfg_strcpy(cfg_lang, "en", sizeof(cfg_lang));
}

int ui_lang_index(void)
{
    if (strcmp(cfg_lang, "ru") == 0) return 1;
    if (strcmp(cfg_lang, "uk") == 0) return 2;
    return 0;
}

const char* ui_str(ui_string_id_t id)
{
    if (id < 0 || id >= UI_STR_COUNT)
        return ui_text[0][UI_LANG_TITLE];

    return ui_text[ui_lang_index()][id];
}
