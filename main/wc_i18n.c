// main/wc_i18n.c -- see wc_i18n.h.
#include "wc_i18n.h"

#define WC_I18N_ZH(id, zh, en) [id] = zh,
#define WC_I18N_EN(id, zh, en) [id] = en,

static const char *const ZH[S_COUNT] = { WC_I18N_STRINGS(WC_I18N_ZH) };
static const char *const EN[S_COUNT] = { WC_I18N_STRINGS(WC_I18N_EN) };

static int s_lang = WC_LANG_ZH;

void wc_i18n_set(int lang)
{
    s_lang = (lang == WC_LANG_EN) ? WC_LANG_EN : WC_LANG_ZH;
}

int wc_i18n_lang(void)
{
    return s_lang;
}

const char *wc_tr_lang(wc_str_t id, int lang)
{
    if ((int)id < 0 || id >= S_COUNT) return "";
    return lang == WC_LANG_EN ? EN[id] : ZH[id];
}

const char *wc_tr(wc_str_t id)
{
    return wc_tr_lang(id, s_lang);
}
