// Interface language. Spanish is the source language: every visible string is
// written in Spanish in the code and wrapped in T(), which returns it in the
// current language (assets/lang/<code>.tsv) or unchanged if it has no entry.
#ifndef SURCO_I18N_H
#define SURCO_I18N_H

// Languages the interface is available in (same order as LANGS in lyrics).
#define UI_LANGS 10
extern const char *const UI_LANG_CODES[UI_LANGS];

// Loads `code` ("es", "en", …). Unknown codes fall back to Spanish.
void i18n_set(const char *code);
const char *i18n_current(void);
// The language of the operating system, if the interface has it; else "en".
const char *i18n_detect(void);

// Thread-safe: the tables are immutable once loaded.
const char *T(const char *es) __attribute__((format_arg(1)));
// T() of `one` when n == 1, of `many` otherwise (both usually contain %d).
const char *TN(int n, const char *one, const char *many) __attribute__((format_arg(2), format_arg(3)));

#endif
