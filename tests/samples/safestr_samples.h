/* LabVIEW measured SAFESTR samples. */

#ifndef CSM_ARGUMENTS_TESTS_SAMPLES_SAFESTR_SAMPLES_H
#define CSM_ARGUMENTS_TESTS_SAMPLES_SAFESTR_SAMPLES_H

#include <stddef.h>

static const char *const LV_SAFESTR_KEYWORDS[] = {
    "->|",
    "->",
    "-@",
    "-&",
    "<-",
    "\r",
    "\n",
    "\t",
    "//",
    ">>>>",
    ">>>",
    ">>",
    ";",
    ",",
};
#define LV_SAFESTR_KEYWORD_COUNT ((size_t)(sizeof(LV_SAFESTR_KEYWORDS) / sizeof(LV_SAFESTR_KEYWORDS[0])))

static const char *const LV_SAFESTR_KEYWORDS_PERCENT[] = {
    "%2D%3E%7C",
    "%2D%3E",
    "%2D%40",
    "%2D%26",
    "%3C%2D",
    "%0D",
    "%0A",
    "%09",
    "%2F%2F",
    "%3E%3E%3E%3E",
    "%3E%3E%3E",
    "%3E%3E",
    "%3B",
    "%2C",
};
#define LV_SAFESTR_KEYWORDS_PERCENT_COUNT ((size_t)(sizeof(LV_SAFESTR_KEYWORDS_PERCENT) / sizeof(LV_SAFESTR_KEYWORDS_PERCENT[0])))

typedef struct lv_safestr_make_case {
    const char *text;
    int ignore;
    const char *expected;
} lv_safestr_make_case_t;

static const lv_safestr_make_case_t LV_SAFESTR_MAKE_CASES[] = {
    {"", 0, ""},
    {"abc", 0, "abc"},
    {"a,b;c", 0, "<SafeStr>a%2Cb%3Bc"},
    {"->|->-@-&<-//;,>>>>>>", 0, "<SafeStr>%2D%3E%7C%2D%3E%2D%40%2D%26%3C%2D%2F%2F%3B%2C%3E%3E%3E%3E%3E%3E"},
    {">>>>", 0, "<SafeStr>%3E%3E%3E%3E"},
    {">>", 0, "<SafeStr>%3E%3E"},
    {">>>", 0, "<SafeStr>%3E%3E%3E"},
    {"<-", 0, "<SafeStr>%3C%2D"},
    {"//", 0, "<SafeStr>%2F%2F"},
    {"a\rb", 0, "<SafeStr>a%0Db"},
    {"a\nb", 0, "<SafeStr>a%0Ab"},
    {"a\r\nb", 0, "<SafeStr>a%0D%0Ab"},
    {"a\tb", 0, "<SafeStr>a%09b"},
    {"100%41", 0, "100%2541"},
    {"50%->", 0, "<SafeStr>50%25%2D%3E"},
    {"C:\\temp\\a.txt", 0, "C:\\temp\\a.txt"},
    {"C:\\data,1\\a;b.txt", 0, "<SafeStr>C:\\data%2C1\\a%3Bb.txt"},
    {"Tag Name", 0, "Tag Name"},
    {"Tag->Name", 0, "<SafeStr>Tag%2D%3EName"},
    {"GPIB0::1::INSTR", 0, "GPIB0::1::INSTR"},
    {"TCPIP0::192.168.1.1::INSTR", 0, "TCPIP0::192.168.1.1::INSTR"},
    {"中文,测试", 0, "<SafeStr>中文%2C测试"},
    {"<SafeStr>a%2Cb", 0, "<SafeStr>a%252Cb"},
    {"abc", 1, "abc"},
    {"a,b;c", 1, "a%2Cb%3Bc"},
    {"100%", 1, "100%25"},
    {"%41", 0, "%2541"},
    {"中%2C文", 0, "中%252C文"},
    {"a\rb", 1, "a%0Db"},
};
#define LV_SAFESTR_MAKE_CASE_COUNT ((size_t)(sizeof(LV_SAFESTR_MAKE_CASES) / sizeof(LV_SAFESTR_MAKE_CASES[0])))

typedef struct lv_safestr_revert_case {
    const char *text;
    int force;
    const char *expected;
} lv_safestr_revert_case_t;

static const lv_safestr_revert_case_t LV_SAFESTR_REVERT_CASES[] = {
    {"<SAFESTR>a%2Cb%3Bc", 0, "a,b;c"},
    {"<SafeStr>a%2Cb%3Bc", 0, "a,b;c"},
    {"<safestr>a%2Cb%3Bc", 0, "a,b;c"},
    {"a%2Cb%3Bc", 0, "a%2Cb%3Bc"},
    {"a%2Cb%3Bc", 1, "a,b;c"},
    {"<SAFESTR>", 0, ""},
    {"<SAFESTR>abc", 0, "abc"},
    {"<SAFESTR>%2D%3E%7C%2D%3E%2D%40%2D%26%3C%2D%2F%2F%3B%2C%3E%3E%3E%3E%3E%3E", 0, "->|->-@-&<-//;,>>>>>>"},
    {"<SAFESTR>100%25", 0, "100%"},
    {"<SAFESTR>%E4%B8%AD%E6%96%87%2C%E6%B5%8B%E8%AF%95", 0, "%E4%B8%AD%E6%96%87,%E6%B5%8B%E8%AF%95"},
    {"<HEXSTR>2600", 0, "<HEXSTR>2600"},
    {"<>abc", 0, "<>abc"},
    {"<SAFESTR>a%zzb", 0, "a%zzb"},
    {"<SAFESTR>a%2", 0, "a%2"},
    {"<SAFESTR>%2D%3E%7C", 1, "->|"},
    {"<SAFESTR>%41", 0, "%41"},
    {"<SAFESTR>%41", 1, "%41"},
    {"%41", 1, "%41"},
    {"<SAFESTR>%7E", 0, "%7E"},
    {"<SAFESTR>a%20b", 0, "a%20b"},
    {"<SAFESTR>%80", 0, "%80"},
    {"<SAFESTR>%C3%A9", 0, "%C3%A9"},
    {"<SAFESTR>%E4%B8%AD", 0, "%E4%B8%AD"},
    {"<SAFESTR>%2c", 0, "%2c"},
    {"<SAFESTR>%252C", 0, "%2C"},
    {"<SAFESTR>%25%41", 0, "%%41"},
    {"<SAFESTR>%00", 0, "%00"},
    {"<SAFESTR>%0D%0A", 0, "\r\n"},
    {"<SAFESTR>a%5Cb", 0, "a%5Cb"},
    {"<SAFESTR>%2C%E4%B8%AD%3B", 0, ",%E4%B8%AD;"},
    {"<SAFESTR>%2F%2F", 0, "//"},
    {"<SAFESTR>%3E%3E%3E%3E", 0, ">>>>"},
    {"<SAFESTR><SAFESTR>abc", 0, "<SAFESTR>abc"},
    {"<SafeStr>abc<SafeStr>", 0, "abc<SafeStr>"},
    {" <SAFESTR>%2C", 0, " <SAFESTR>%2C"},
    {"<SafeStr>中文%2C测试", 0, "中文,测试"},
};
#define LV_SAFESTR_REVERT_CASE_COUNT ((size_t)(sizeof(LV_SAFESTR_REVERT_CASES) / sizeof(LV_SAFESTR_REVERT_CASES[0])))

typedef struct lv_safestr_revert_bytes_case {
    const char *text;
    const char *expected;
} lv_safestr_revert_bytes_case_t;

static const lv_safestr_revert_bytes_case_t LV_SAFESTR_REVERT_BYTES[] = {
    {"<SAFESTR>x%0D%0Ay", "x\r\ny"},
    {"<SAFESTR>x%0Dy", "x\ry"},
    {"<SAFESTR>x%09y", "x\ty"},
    {"<SAFESTR>x%41y", "x%41y"},
    {"<SAFESTR>x%25y", "x%y"},
    {"<SAFESTR>x%C3%A9y", "x%C3%A9y"},
};
#define LV_SAFESTR_REVERT_BYTES_COUNT ((size_t)(sizeof(LV_SAFESTR_REVERT_BYTES) / sizeof(LV_SAFESTR_REVERT_BYTES[0])))

typedef struct lv_safestr_roundtrip_case {
    const char *text;
    int ignore;
    const char *written;
    const char *origin;
} lv_safestr_roundtrip_case_t;

static const lv_safestr_roundtrip_case_t LV_SAFESTR_ROUNDTRIP[] = {
    {"", 0, "", ""},
    {"abc", 0, "abc", "abc"},
    {"a,b;c", 0, "<SafeStr>a%2Cb%3Bc", "a,b;c"},
    {"->|->-@-&<-//;,>>>>>>", 0, "<SafeStr>%2D%3E%7C%2D%3E%2D%40%2D%26%3C%2D%2F%2F%3B%2C%3E%3E%3E%3E%3E%3E", "->|->-@-&<-//;,>>>>>>"},
    {">>>>", 0, "<SafeStr>%3E%3E%3E%3E", ">>>>"},
    {">>", 0, "<SafeStr>%3E%3E", ">>"},
    {">>>", 0, "<SafeStr>%3E%3E%3E", ">>>"},
    {"<-", 0, "<SafeStr>%3C%2D", "<-"},
    {"//", 0, "<SafeStr>%2F%2F", "//"},
    {"a\rb", 0, "<SafeStr>a%0Db", "a\rb"},
    {"a\nb", 0, "<SafeStr>a%0Ab", "a\nb"},
    {"a\r\nb", 0, "<SafeStr>a%0D%0Ab", "a\r\nb"},
    {"a\tb", 0, "<SafeStr>a%09b", "a\tb"},
    {"100%41", 0, "100%2541", "100%41"},
    {"50%->", 0, "<SafeStr>50%25%2D%3E", "50%->"},
    {"C:\\temp\\a.txt", 0, "C:\\temp\\a.txt", "C:\\temp\\a.txt"},
    {"C:\\data,1\\a;b.txt", 0, "<SafeStr>C:\\data%2C1\\a%3Bb.txt", "C:\\data,1\\a;b.txt"},
    {"Tag Name", 0, "Tag Name", "Tag Name"},
    {"Tag->Name", 0, "<SafeStr>Tag%2D%3EName", "Tag->Name"},
    {"GPIB0::1::INSTR", 0, "GPIB0::1::INSTR", "GPIB0::1::INSTR"},
    {"TCPIP0::192.168.1.1::INSTR", 0, "TCPIP0::192.168.1.1::INSTR", "TCPIP0::192.168.1.1::INSTR"},
    {"<SafeStr>a%2Cb", 0, "<SafeStr>a%252Cb", "a%2Cb"},
    {"abc", 1, "abc", "abc"},
    {"a,b;c", 1, "a%2Cb%3Bc", "a,b;c"},
    {"100%", 1, "100%25", "100%"},
};
#define LV_SAFESTR_ROUNDTRIP_COUNT ((size_t)(sizeof(LV_SAFESTR_ROUNDTRIP) / sizeof(LV_SAFESTR_ROUNDTRIP[0])))

typedef struct lv_argument_type_case {
    const char *argument;
    const char *expected;
} lv_argument_type_case_t;

static const lv_argument_type_case_t LV_ARGUMENT_TYPES[] = {
    {"<SAFESTR>abc", "SAFESTR"},
    {"<SafeStr>a%2Cb", "SafeStr"},
    {"<HEXSTR>2600", "HEXSTR"},
    {"<ErrStr>[Error: 1]x", "ErrStr"},
    {"<safestr>a%2Cb", "safestr"},
    {"abc", ""},
    {"<>abc", ""},
    {"", ""},
};
#define LV_ARGUMENT_TYPE_COUNT ((size_t)(sizeof(LV_ARGUMENT_TYPES) / sizeof(LV_ARGUMENT_TYPES[0])))

#endif /* CSM_ARGUMENTS_TESTS_SAMPLES_SAFESTR_SAMPLES_H */
