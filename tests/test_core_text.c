#include "test_util.h"

#undef TEST_SUMMARY
#define TEST_SUMMARY()                                                   \
    (printf("test_core_text: %d checks, %d failures\n", g_test_checks,   \
            g_test_failures),                                            \
     g_test_failures == 0 ? 0 : 1)

static csm_arg_str_view_t sv(const char *text)
{
    return csm_arg_str_view_of(text, strlen(text));
}

static csm_arg_str_view_t view_of_str(const csm_arg_str_t *str)
{
    return csm_arg_str_view_of(str->data, str->len);
}

/* ------------------------------------------------------------------------- */
/* protocol                                                                  */
/* ------------------------------------------------------------------------- */

static void expect_argument_type(const char *text, const char *expected)
{
    csm_arg_str_t type = {NULL, 0};
    TEST_OK(csm_arg_argument_type(sv(text), &type));
    TEST_STR_EQ(view_of_str(&type), expected);
    csm_arg_str_free(&type);
}

static void expect_split(const char *text, const char *expected_type,
                         const char *expected_body)
{
    csm_arg_str_t type = {NULL, 0};
    csm_arg_str_view_t body = {NULL, 0};
    TEST_OK(csm_arg_split_argument_type(sv(text), &type, &body));
    TEST_STR_EQ(view_of_str(&type), expected_type);
    TEST_STR_EQ(body, expected_body);
    csm_arg_str_free(&type);
}

static void test_protocol_argument_type(void)
{
    static const struct {
        const char *text;
        const char *expected;
    } cases[] = {
        {"<SAFESTR>abc", "SAFESTR"},
        {"<SafeStr>a%2Cb", "SafeStr"},
        {"<HEXSTR>2600", "HEXSTR"},
        {"<ErrStr>[Error: 1]x", "ErrStr"},
        {"<safestr>a%2Cb", "safestr"},
        {"<MassData>Start:0;Size:0", "MassData"},
        {"abc", ""},
        {"<>abc", ""},
        {"", ""},
        {"<>", ""},
        {"<SAFESTR>", "SAFESTR"},
        {"<ErrStr[Error: 5]y", ""},
        {"<SafeStr", ""},
        {"<a<b>>x", ""},
        {"< >x", " "},
        {" <SAFESTR>abc", ""},
        {"abc<SafeStr>", ""},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        expect_argument_type(cases[i].text, cases[i].expected);
    }

    {
        csm_arg_str_t type = {NULL, 0};
        csm_arg_str_view_t null_view = csm_arg_str_view_of(NULL, 0);
        TEST_OK(csm_arg_argument_type(null_view, &type));
        TEST_STR_EQ(view_of_str(&type), "");
        csm_arg_str_free(&type);
    }
}

static void test_protocol_split(void)
{
    static const struct {
        const char *text;
        const char *type;
        const char *body;
    } cases[] = {
        {"<SafeStr>a%2Cb", "SafeStr", "a%2Cb"},
        {"<SAFESTR>abc", "SAFESTR", "abc"},
        {"<HEXSTR>2600", "HEXSTR", "2600"},
        {"<ErrStr>[Error: 1]x", "ErrStr", "[Error: 1]x"},
        {"<safestr>a%2Cb", "safestr", "a%2Cb"},
        {"abc", "", "abc"},
        {"<>abc", "", "abc"},
        {"", "", ""},
        {"<>", "", ""},
        {"<SAFESTR>", "SAFESTR", ""},
        {"<SafeStr><SafeStr>abc", "SafeStr", "<SafeStr>abc"},
        {" <SAFESTR>%2C", "", " <SAFESTR>%2C"},
        {"<ErrStr[Error: 5]y", "", "<ErrStr[Error: 5]y"},
        {"<a<b>>x", "", "<a<b>>x"},
        {"< >x", " ", "x"},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        expect_split(cases[i].text, cases[i].type, cases[i].body);
    }

    /* 带非空标记时，`<标记>` 与正文可原样拼回输入 */
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        char joined[128];
        if (cases[i].type[0] == '\0') {
            continue;
        }
        snprintf(joined, sizeof(joined), "<%s>%s", cases[i].type, cases[i].body);
        TEST_STR_EQ(sv(joined), cases[i].text);
    }

    {
        csm_arg_str_t type = {NULL, 0};
        csm_arg_str_view_t body = {NULL, 0};
        csm_arg_str_view_t null_view = csm_arg_str_view_of(NULL, 0);
        TEST_OK(csm_arg_split_argument_type(null_view, &type, &body));
        TEST_STR_EQ(view_of_str(&type), "");
        TEST_INT_EQ(body.len, 0);
        csm_arg_str_free(&type);
    }
}

static void test_protocol_split_aliases_input(void)
{
    char buffer[] = "<SafeStr>a%2Cb";
    csm_arg_str_t type = {NULL, 0};
    csm_arg_str_view_t body = {NULL, 0};

    TEST_OK(csm_arg_split_argument_type(sv(buffer), &type, &body));
    TEST_STR_EQ(view_of_str(&type), "SafeStr");
    TEST_STR_EQ(body, "a%2Cb");
    TEST_CHECK(body.data == buffer + 9);
    TEST_CHECK(body.len == 5);
    csm_arg_str_free(&type);

    {
        char buffer2[] = "<>abc";
        type.data = NULL;
        type.len = 0;
        body.data = NULL;
        body.len = 0;
        TEST_OK(csm_arg_split_argument_type(sv(buffer2), &type, &body));
        TEST_STR_EQ(view_of_str(&type), "");
        TEST_STR_EQ(body, "abc");
        TEST_CHECK(body.data == buffer2 + 2);
        csm_arg_str_free(&type);
    }

    {
        char buffer3[] = "plain";
        type.data = NULL;
        type.len = 0;
        body.data = NULL;
        body.len = 0;
        TEST_OK(csm_arg_split_argument_type(sv(buffer3), &type, &body));
        TEST_STR_EQ(view_of_str(&type), "");
        TEST_STR_EQ(body, "plain");
        TEST_CHECK(body.data == buffer3);
        csm_arg_str_free(&type);
    }

    {
        char buffer4[] = "<ErrStr[Error: 5]y";
        type.data = NULL;
        type.len = 0;
        body.data = NULL;
        body.len = 0;
        TEST_OK(csm_arg_split_argument_type(sv(buffer4), &type, &body));
        TEST_STR_EQ(view_of_str(&type), "");
        TEST_STR_EQ(body, "<ErrStr[Error: 5]y");
        TEST_CHECK(body.data == buffer4);
        TEST_CHECK(body.len == strlen(buffer4));
        csm_arg_str_free(&type);
    }
}

/* ------------------------------------------------------------------------- */
/* C 字符串辅助函数                                                          */
/* ------------------------------------------------------------------------- */

static void test_c_strlen(void)
{
    static const char embedded[] = {'a', 'b', '\0', 'c', 'd', '\0'};
    char buffer[2] = {0, 0};
    char saved_error[128];

    TEST_U64_EQ(csm_arg_strlen(NULL), 0);
    TEST_U64_EQ(csm_arg_strlen(""), 0);
    TEST_U64_EQ(csm_arg_strlen("abc"), 3);
    TEST_U64_EQ(csm_arg_strlen("中文"), 6);
    TEST_U64_EQ(csm_arg_strlen(embedded), 2);

    /* strlen 不写 csm_arg_last_error() */
    TEST_INT_EQ(csm_arg_strcpy(buffer, 1, "abc"), CSM_ARG_ERROR_FORMAT);
    TEST_CHECK(csm_arg_last_error()[0] != '\0');
    snprintf(saved_error, sizeof(saved_error), "%s", csm_arg_last_error());
    TEST_U64_EQ(csm_arg_strlen(NULL), 0);
    TEST_U64_EQ(csm_arg_strlen("abc"), 3);
    TEST_STR_EQ(csm_arg_str_view_cstr(csm_arg_last_error()), saved_error);
}

static void test_c_strcpy_basic(void)
{
    {
        char buffer[16];
        memset(buffer, 0x5A, sizeof(buffer));
        TEST_OK(csm_arg_strcpy(buffer + 2, 4, "abc"));
        TEST_CHECK(memcmp(buffer + 2, "abc", 4) == 0);
        TEST_CHECK((unsigned char)buffer[1] == 0x5A);
        TEST_CHECK((unsigned char)buffer[6] == 0x5A);
    }

    {
        char buffer[16];
        memset(buffer, 0x5A, sizeof(buffer));
        TEST_OK(csm_arg_strcpy(buffer + 1, 10, "abc"));
        TEST_CHECK(memcmp(buffer + 1, "abc", 4) == 0);
        TEST_CHECK((unsigned char)buffer[0] == 0x5A);
        TEST_CHECK((unsigned char)buffer[5] == 0x5A);
        TEST_CHECK((unsigned char)buffer[11] == 0x5A);
    }

    {
        char buffer[16];
        memset(buffer, 0x5A, sizeof(buffer));
        TEST_OK(csm_arg_strcpy(buffer + 1, 1, ""));
        TEST_CHECK(buffer[1] == '\0');
        TEST_CHECK((unsigned char)buffer[0] == 0x5A);
        TEST_CHECK((unsigned char)buffer[2] == 0x5A);
    }

    /* src == NULL 按空串处理，只写单个 NUL */
    {
        char buffer[16];
        memset(buffer, 0x5A, sizeof(buffer));
        TEST_OK(csm_arg_strcpy(buffer + 1, 8, NULL));
        TEST_CHECK(buffer[1] == '\0');
        TEST_CHECK((unsigned char)buffer[0] == 0x5A);
        TEST_CHECK((unsigned char)buffer[2] == 0x5A);
        TEST_CHECK((unsigned char)buffer[9] == 0x5A);
    }

    {
        char buffer[16];
        memset(buffer, 0x5A, sizeof(buffer));
        TEST_OK(csm_arg_strcpy(buffer + 1, 1, NULL));
        TEST_CHECK(buffer[1] == '\0');
        TEST_CHECK((unsigned char)buffer[0] == 0x5A);
        TEST_CHECK((unsigned char)buffer[2] == 0x5A);
    }

    /* UTF-8 多字节按字节复制 */
    {
        char buffer[16];
        static const char chinese[] = "中文";
        memset(buffer, 0x5A, sizeof(buffer));
        TEST_OK(csm_arg_strcpy(buffer + 1, sizeof(chinese), chinese));
        TEST_CHECK(memcmp(buffer + 1, "\xE4\xB8\xAD\xE6\x96\x87\x00", 7) == 0);
        TEST_CHECK((unsigned char)buffer[0] == 0x5A);
        TEST_CHECK((unsigned char)buffer[8] == 0x5A);
    }

    /* 目标无效时不写任何字节 */
    TEST_INT_EQ(csm_arg_strcpy(NULL, 8, "abc"), CSM_ARG_ERROR_INVALID_ARGUMENT);
    TEST_CHECK(csm_arg_last_error()[0] != '\0');
    TEST_INT_EQ(csm_arg_strcpy(NULL, 8, NULL), CSM_ARG_ERROR_INVALID_ARGUMENT);
    TEST_CHECK(csm_arg_last_error()[0] != '\0');
    TEST_INT_EQ(csm_arg_strcpy(NULL, 0, "abc"), CSM_ARG_ERROR_INVALID_ARGUMENT);
    TEST_CHECK(csm_arg_last_error()[0] != '\0');
    {
        char buffer[4] = {'x', 'y', 'z', 'w'};
        TEST_INT_EQ(csm_arg_strcpy(buffer, 0, "abc"),
                    CSM_ARG_ERROR_INVALID_ARGUMENT);
        TEST_CHECK(memcmp(buffer, "xyzw", 4) == 0);
        TEST_CHECK(csm_arg_last_error()[0] != '\0');
        TEST_INT_EQ(csm_arg_strcpy(buffer, 0, NULL),
                    CSM_ARG_ERROR_INVALID_ARGUMENT);
        TEST_CHECK(memcmp(buffer, "xyzw", 4) == 0);
        TEST_CHECK(csm_arg_last_error()[0] != '\0');
    }

    /* 截断：dst_size == 1、dst_size == L 与一般截断 */
    {
        char buffer[12];
        memset(buffer, 0x5A, sizeof(buffer));
        TEST_INT_EQ(csm_arg_strcpy(buffer + 3, 1, "abc"), CSM_ARG_ERROR_FORMAT);
        TEST_CHECK(buffer[3] == '\0');
        TEST_CHECK((unsigned char)buffer[2] == 0x5A);
        TEST_CHECK((unsigned char)buffer[4] == 0x5A);
        TEST_CHECK(csm_arg_last_error()[0] != '\0');
    }
    {
        char buffer[12];
        memset(buffer, 0x5A, sizeof(buffer));
        TEST_INT_EQ(csm_arg_strcpy(buffer + 3, 3, "abc"), CSM_ARG_ERROR_FORMAT);
        TEST_CHECK(memcmp(buffer + 3, "ab\0", 3) == 0);
        TEST_CHECK((unsigned char)buffer[2] == 0x5A);
        TEST_CHECK((unsigned char)buffer[6] == 0x5A);
        TEST_CHECK(csm_arg_last_error()[0] != '\0');
    }
    {
        char buffer[12];
        memset(buffer, 0x5A, sizeof(buffer));
        TEST_INT_EQ(csm_arg_strcpy(buffer + 3, 4, "abcdef"),
                    CSM_ARG_ERROR_FORMAT);
        TEST_CHECK(memcmp(buffer + 3, "abc\0", 4) == 0);
        TEST_CHECK((unsigned char)buffer[2] == 0x5A);
        TEST_CHECK((unsigned char)buffer[7] == 0x5A);
        TEST_CHECK(csm_arg_last_error()[0] != '\0');
    }

    /* dst == src：完整长度保持不变，截断时仍写入 NUL */
    {
        char buffer[10] = "hello";
        TEST_OK(csm_arg_strcpy(buffer, sizeof(buffer), buffer));
        TEST_STR_EQ(csm_arg_str_view_cstr(buffer), "hello");
        TEST_INT_EQ(csm_arg_strcpy(buffer, 4, buffer), CSM_ARG_ERROR_FORMAT);
        TEST_STR_EQ(csm_arg_str_view_cstr(buffer), "hel");
        TEST_CHECK(csm_arg_last_error()[0] != '\0');
    }
}

static void test_c_strcpy_large(void)
{
    const size_t length = 1024u * 1024u;
    const size_t half = 512u * 1024u;
    char *src = (char *)malloc(length + 1u);
    char *dst = (char *)malloc(length + 1u + 16u);
    size_t i;

    TEST_CHECK(src != NULL);
    TEST_CHECK(dst != NULL);
    if (src == NULL || dst == NULL) {
        free(src);
        free(dst);
        return;
    }
    for (i = 0; i < length; ++i) {
        src[i] = (char)(0x20 + (i % 95u));
    }
    src[length] = '\0';

    memset(dst, 0x5A, length + 1u + 16u);
    TEST_OK(csm_arg_strcpy(dst + 8, length + 1u, src));
    TEST_CHECK(memcmp(dst + 8, src, length + 1u) == 0);
    TEST_CHECK((unsigned char)dst[7] == 0x5A);
    TEST_CHECK((unsigned char)dst[8 + length + 1u] == 0x5A);

    memset(dst, 0x5A, length + 1u + 16u);
    TEST_INT_EQ(csm_arg_strcpy(dst + 8, half, src), CSM_ARG_ERROR_FORMAT);
    TEST_CHECK(memcmp(dst + 8, src, half - 1u) == 0);
    TEST_CHECK(dst[8 + half - 1u] == '\0');
    TEST_CHECK((unsigned char)dst[7] == 0x5A);
    TEST_CHECK((unsigned char)dst[8 + half] == 0x5A);
    TEST_CHECK((unsigned char)dst[8 + half + 1u] == 0x5A);
    TEST_CHECK(csm_arg_last_error()[0] != '\0');

    free(dst);
    free(src);
}

/* ------------------------------------------------------------------------- */
/* SAFESTR                                                                   */
/* ------------------------------------------------------------------------- */

static void expect_make(const char *text, int ignore, const char *expected)
{
    csm_arg_str_t out = {NULL, 0};
    TEST_OK(csm_arg_make_string_arguments_safe(sv(text), ignore, &out));
    TEST_STR_EQ(view_of_str(&out), expected);
    csm_arg_str_free(&out);
}

static void expect_revert(const char *text, int force, const char *expected)
{
    csm_arg_str_t out = {NULL, 0};
    TEST_OK(csm_arg_revert_arguments_safe_string(sv(text), force, &out));
    TEST_STR_EQ(view_of_str(&out), expected);
    csm_arg_str_free(&out);
}

static void test_safestr_keyword_table(void)
{
    static const char *const keywords[] = {
        "->|", "->", "-@", "-&", "<-", "\r", "\n", "\t",
        "//", ">>>>", ">>>", ">>", ";", ","
    };
    static const char *const keywords_percent[] = {
        "%2D%3E%7C", "%2D%3E", "%2D%40", "%2D%26", "%3C%2D", "%0D", "%0A",
        "%09", "%2F%2F", "%3E%3E%3E%3E", "%3E%3E%3E", "%3E%3E", "%3B", "%2C"
    };
    size_t count = sizeof(keywords) / sizeof(keywords[0]);
    size_t i;

    TEST_INT_EQ(sizeof(keywords_percent) / sizeof(keywords_percent[0]), count);
    for (i = 0; i < count; ++i) {
        char marker_input[64];
        char revert_input[64];
        snprintf(marker_input, sizeof(marker_input), "<SafeStr>%s",
                 keywords_percent[i]);
        snprintf(revert_input, sizeof(revert_input), "<SafeStr>%s",
                 keywords_percent[i]);
        expect_make(keywords[i], 0, marker_input);
        expect_make(keywords[i], 1, keywords_percent[i]);
        expect_revert(revert_input, 0, keywords[i]);
        expect_revert(keywords_percent[i], 1, keywords[i]);
    }
}

static void test_safestr_make_samples(void)
{
    static const struct {
        const char *text;
        int ignore;
        const char *expected;
    } cases[] = {
        /* labview_codec_samples.MAKE_STRING_ARGUMENTS_SAFE */
        {"abc", 0, "abc"},
        {"abc", 1, "abc"},
        {"a,b;c", 0, "<SafeStr>a%2Cb%3Bc"},
        {"a,b", 1, "a%2Cb"},
        {"a->b", 0, "<SafeStr>a%2D%3Eb"},
        {"->|->-@-&<-//;,>>>>>>", 0,
         "<SafeStr>%2D%3E%7C%2D%3E%2D%40%2D%26%3C%2D%2F%2F%3B%2C%3E%3E%3E%3E%3E%3E"},
        {"a\r\nb", 0, "<SafeStr>a%0D%0Ab"},
        {"a\tb", 0, "<SafeStr>a%09b"},
        {"100%41", 0, "100%2541"},
        /* labview_safestr_samples.MAKE_STRING_ARGUMENTS_SAFE */
        {"", 0, ""},
        {">>>>", 0, "<SafeStr>%3E%3E%3E%3E"},
        {">>", 0, "<SafeStr>%3E%3E"},
        {">>>", 0, "<SafeStr>%3E%3E%3E"},
        {"<-", 0, "<SafeStr>%3C%2D"},
        {"//", 0, "<SafeStr>%2F%2F"},
        {"a\rb", 0, "<SafeStr>a%0Db"},
        {"a\nb", 0, "<SafeStr>a%0Ab"},
        {"50%->", 0, "<SafeStr>50%25%2D%3E"},
        {"C:\\temp\\a.txt", 0, "C:\\temp\\a.txt"},
        {"C:\\data,1\\a;b.txt", 0, "<SafeStr>C:\\data%2C1\\a%3Bb.txt"},
        {"Tag Name", 0, "Tag Name"},
        {"Tag->Name", 0, "<SafeStr>Tag%2D%3EName"},
        {"GPIB0::1::INSTR", 0, "GPIB0::1::INSTR"},
        {"TCPIP0::192.168.1.1::INSTR", 0, "TCPIP0::192.168.1.1::INSTR"},
        {"中文,测试", 0, "<SafeStr>中文%2C测试"},
        {"<SafeStr>a%2Cb", 0, "<SafeStr>a%252Cb"},
        {"a,b;c", 1, "a%2Cb%3Bc"},
        {"100%", 1, "100%25"},
        {"%41", 0, "%2541"},
        {"中%2C文", 0, "中%252C文"},
        {"a\rb", 1, "a%0Db"},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        expect_make(cases[i].text, cases[i].ignore, cases[i].expected);
    }
}

static void test_safestr_revert_samples(void)
{
    static const struct {
        const char *text;
        int force;
        const char *expected;
    } cases[] = {
        /* labview_codec_samples.REVERT_ARGUMENTS_SAFE_STRING */
        {"<SAFESTR>a%2Cb%3Bc", 0, "a,b;c"},
        {"a%2Cb%3Bc", 0, "a%2Cb%3Bc"},
        {"a%2Cb%3Bc", 1, "a,b;c"},
        /* labview_safestr_samples.REVERT_ARGUMENTS_SAFE_STRING */
        {"<SafeStr>a%2Cb%3Bc", 0, "a,b;c"},
        {"<safestr>a%2Cb%3Bc", 0, "a,b;c"},
        {"<SAFESTR>", 0, ""},
        {"<SAFESTR>abc", 0, "abc"},
        {"<SAFESTR>%2D%3E%7C%2D%3E%2D%40%2D%26%3C%2D%2F%2F%3B%2C%3E%3E%3E%3E%3E%3E",
         0, "->|->-@-&<-//;,>>>>>>"},
        {"<SAFESTR>100%25", 0, "100%"},
        {"<SAFESTR>%E4%B8%AD%E6%96%87%2C%E6%B5%8B%E8%AF%95", 0,
         "%E4%B8%AD%E6%96%87,%E6%B5%8B%E8%AF%95"},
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
        /* labview_safestr_samples.REVERT_BYTES */
        {"<SAFESTR>x%0D%0Ay", 0, "x\r\ny"},
        {"<SAFESTR>x%0Dy", 0, "x\ry"},
        {"<SAFESTR>x%09y", 0, "x\ty"},
        {"<SAFESTR>x%41y", 0, "x%41y"},
        {"<SAFESTR>x%25y", 0, "x%y"},
        {"<SAFESTR>x%C3%A9y", 0, "x%C3%A9y"},
        /* extra force behavior */
        {" <SAFESTR>%2C", 1, " <SAFESTR>,"},
        {"<HEXSTR>a%2Cb", 1, "<HEXSTR>a,b"},
        {"<HEXSTR>a%2Cb", 0, "<HEXSTR>a%2Cb"},
        {"<SaFeStR>a%2Cb", 0, "a,b"},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        expect_revert(cases[i].text, cases[i].force, cases[i].expected);
    }
}

static int test_starts_with_safestr_ci(const char *text)
{
    static const char marker[] = "<SAFESTR>";
    size_t i;

    if (strlen(text) < sizeof(marker) - 1) {
        return 0;
    }
    for (i = 0; i < sizeof(marker) - 1; ++i) {
        char ch = text[i];
        if (ch >= 'a' && ch <= 'z') {
            ch = (char)(ch - 'a' + 'A');
        }
        if (ch != marker[i]) {
            return 0;
        }
    }
    return 1;
}

static void test_safestr_make_revert_cases(void)
{
    static const struct {
        const char *text;
        int ignore;
        const char *written;
        const char *origin;
    } cases[] = {
        {"", 0, "", ""},
        {"abc", 0, "abc", "abc"},
        {"a,b;c", 0, "<SafeStr>a%2Cb%3Bc", "a,b;c"},
        {"->|->-@-&<-//;,>>>>>>", 0,
         "<SafeStr>%2D%3E%7C%2D%3E%2D%40%2D%26%3C%2D%2F%2F%3B%2C%3E%3E%3E%3E%3E%3E",
         "->|->-@-&<-//;,>>>>>>"},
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
        {"C:\\data,1\\a;b.txt", 0, "<SafeStr>C:\\data%2C1\\a%3Bb.txt",
         "C:\\data,1\\a;b.txt"},
        {"Tag Name", 0, "Tag Name", "Tag Name"},
        {"Tag->Name", 0, "<SafeStr>Tag%2D%3EName", "Tag->Name"},
        {"GPIB0::1::INSTR", 0, "GPIB0::1::INSTR", "GPIB0::1::INSTR"},
        {"TCPIP0::192.168.1.1::INSTR", 0, "TCPIP0::192.168.1.1::INSTR",
         "TCPIP0::192.168.1.1::INSTR"},
        {"<SafeStr>a%2Cb", 0, "<SafeStr>a%252Cb", "a%2Cb"},
        {"abc", 1, "abc", "abc"},
        {"a,b;c", 1, "a%2Cb%3Bc", "a,b;c"},
        {"100%", 1, "100%25", "100%"},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        csm_arg_str_t written = {NULL, 0};
        csm_arg_str_t origin = {NULL, 0};
        TEST_OK(csm_arg_make_string_arguments_safe(sv(cases[i].text),
                                                   cases[i].ignore, &written));
        TEST_STR_EQ(view_of_str(&written), cases[i].written);
        TEST_OK(csm_arg_revert_arguments_safe_string(view_of_str(&written), 1,
                                                      &origin));
        TEST_STR_EQ(view_of_str(&origin), cases[i].origin);
        /* 非 <SAFESTR> 开头的文本，写出再还原后应与输入一致 */
        if (!test_starts_with_safestr_ci(cases[i].text)) {
            TEST_STR_EQ(view_of_str(&origin), cases[i].text);
        }
        csm_arg_str_free(&origin);
        csm_arg_str_free(&written);
    }
}

static void test_safestr_roundtrip_and_specials(void)
{
    static const char *const texts[] = {
        "", "abc", "a,b;c", "100%41", "%2C", "a->|b", "中文,测试",
        "a\tb\r\nc"
    };
    static const char *const only_keyword_table[] = {
        "%41", "%7E", "a%20b", "%80", "%C3%A9", "%E4%B8%AD", "%2c", "%00",
        "a%5Cb"
    };
    size_t i;

    for (i = 0; i < sizeof(texts) / sizeof(texts[0]); ++i) {
        csm_arg_str_t safe = {NULL, 0};
        csm_arg_str_t back = {NULL, 0};
        TEST_OK(csm_arg_make_string_arguments_safe(sv(texts[i]), 0, &safe));
        TEST_OK(csm_arg_revert_arguments_safe_string(view_of_str(&safe), 1,
                                                      &back));
        TEST_STR_EQ(view_of_str(&back), texts[i]);
        csm_arg_str_free(&back);
        csm_arg_str_free(&safe);
    }

    for (i = 0;
         i < sizeof(only_keyword_table) / sizeof(only_keyword_table[0]); ++i) {
        char input[64];
        snprintf(input, sizeof(input), "<SAFESTR>%s", only_keyword_table[i]);
        expect_revert(input, 0, only_keyword_table[i]);
    }
    expect_revert("<SAFESTR>%252C", 0, "%2C");
    expect_revert("<SAFESTR>%25%41", 0, "%%41");

    /* 未加标记的安全串在 force 模式下仍可还原 */
    {
        csm_arg_str_t safe = {NULL, 0};
        TEST_OK(csm_arg_make_string_arguments_safe(sv("a,b"), 1, &safe));
        TEST_STR_EQ(view_of_str(&safe), "a%2Cb");
        csm_arg_str_free(&safe);
    }
    expect_revert("a%2Cb", 1, "a,b");
    expect_revert("a%2Cb", 0, "a%2Cb");

    /* 非 ASCII 不被转义，`%` 的转义可还原 */
    {
        csm_arg_str_t safe = {NULL, 0};
        expect_make("中%文", 0, "中%25文");
        TEST_OK(csm_arg_make_string_arguments_safe(sv("中%文"), 0, &safe));
        expect_revert(view_of_str(&safe).data, 1, "中%文");
        csm_arg_str_free(&safe);
    }

    /* 裸 % 转义为 %25，且不触发类型标记 */
    expect_make("100%", 0, "100%25");
    expect_make("100%", 1, "100%25");
    expect_make("%", 0, "%25");
    expect_revert("100%25", 1, "100%");
    expect_revert("<SAFESTR>100%25", 0, "100%");

    /* 标记只在开头，不区分大小写；无标记且不强制转换时原样返回 */
    expect_revert("<SAFESTR><SAFESTR>abc", 0, "<SAFESTR>abc");
    expect_revert("<SafeStr>abc<SafeStr>", 0, "abc<SafeStr>");
    expect_revert(" <SAFESTR>%2C", 0, " <SAFESTR>%2C");
    expect_revert("<HEXSTR>2600", 0, "<HEXSTR>2600");
    expect_revert("a%2Cb%3Bc", 0, "a%2Cb%3Bc");
    expect_revert("abc", 1, "abc");
    expect_revert("<safestr>a%2Cb", 0, "a,b");
}

static void test_safestr_null_and_ignore(void)
{
    csm_arg_str_view_t null_view = csm_arg_str_view_of(NULL, 0);
    csm_arg_str_t out = {NULL, 0};
    static const int flags[] = {0, 1};
    size_t i;

    for (i = 0; i < sizeof(flags) / sizeof(flags[0]); ++i) {
        out.data = NULL;
        out.len = 0;
        TEST_OK(csm_arg_make_string_arguments_safe(null_view, flags[i], &out));
        TEST_STR_EQ(view_of_str(&out), "");
        csm_arg_str_free(&out);

        out.data = NULL;
        out.len = 0;
        TEST_OK(csm_arg_revert_arguments_safe_string(null_view, flags[i], &out));
        TEST_STR_EQ(view_of_str(&out), "");
        csm_arg_str_free(&out);
    }

    expect_make("", 0, "");
    expect_make("", 1, "");
    expect_revert("", 0, "");
    expect_revert("", 1, "");

    expect_make("abc", 0, "abc");
    expect_make("abc", 1, "abc");
    expect_make("a,b;c", 0, "<SafeStr>a%2Cb%3Bc");
    expect_make("a,b;c", 1, "a%2Cb%3Bc");
    expect_make("->", 0, "<SafeStr>%2D%3E");
    expect_make("->", 1, "%2D%3E");
}

/* ------------------------------------------------------------------------- */
/* ERRSTR                                                                    */
/* ------------------------------------------------------------------------- */

static void expect_error_encode(int status, int64_t code, const char *source,
                                const char *expected)
{
    csm_arg_str_t out = {NULL, 0};
    TEST_OK(csm_arg_convert_error_to_argument(status, code, sv(source), &out));
    TEST_STR_EQ(view_of_str(&out), expected);
    csm_arg_str_free(&out);
}

static void expect_error_encode_reject(int status, int64_t code,
                                       const char *source)
{
    csm_arg_str_t out = {NULL, 0};
    TEST_FORMAT_ERROR(
        csm_arg_convert_error_to_argument(status, code, sv(source), &out));
    csm_arg_str_free(&out);
}

static void expect_error_decode(const char *argument, int expected_status,
                                int64_t expected_code,
                                const char *expected_source)
{
    csm_arg_error_t error;
    memset(&error, 0, sizeof(error));
    TEST_OK(csm_arg_convert_argument_to_error(sv(argument), &error));
    TEST_INT_EQ(error.status != 0, expected_status != 0);
    TEST_INT_EQ((long long)error.code, (long long)expected_code);
    TEST_STR_EQ(csm_arg_str_view_of(error.source.data, error.source.len),
                expected_source);
    csm_arg_error_free(&error);
}

static void test_errorstr_encode_samples(void)
{
    static const struct {
        int status;
        int64_t code;
        const char *source;
        const char *expected;
    } cases[] = {
        /* labview_codec_samples.ERROR_TO_ARGUMENT */
        {1, -1, "plain", "<ErrStr>[Error: -1]plain"},
        {1, 42, "a,b;c", "<ErrStr>[Error: 42]a%2Cb%3Bc"},
        {1, 42, "100%", "<ErrStr>[Error: 42]100%25"},
        {0, 1, "warning text", "<ErrStr>[Warning: 1]warning text"},
        {0, 1, "warn", "<ErrStr>[Warning: 1]warn"},
        {1, 7, "line1\r\nline2", "<ErrStr>[Error: 7]line1%0D%0Aline2"},
        {0, 0, "text", ""},
        {1, 0, "", ""},
        /* labview_errstr_samples.ERROR_TO_ARGUMENT */
        {1, 0, "source", ""},
        {0, -2, "neg warning", "<ErrStr>[Warning: -2]neg warning"},
        {1, -2147483648LL, "min", "<ErrStr>[Error: -2147483648]min"},
        {1, 2147483647LL, "max", "<ErrStr>[Error: 2147483647]max"},
        {1, 1, "", "<ErrStr>[Error: 1]"},
        {1, 1, "<>", "<ErrStr>[Error: 1]<>"},
        {1, 1, "a->b", "<ErrStr>[Error: 1]a%2D%3Eb"},
        {1, 1, "a\tb", "<ErrStr>[Error: 1]a%09b"},
        {1, 1, "中文", "<ErrStr>[Error: 1]中文"},
        {1, 1, "[Error: 5]text", "<ErrStr>[Error: 1][Error: 5]text"},
        {1, 1, "a;b", "<ErrStr>[Error: 1]a%3Bb"},
        {1, 1, "C:\\path\\x", "<ErrStr>[Error: 1]C:\\path\\x"},
        {1, 1, "\"quoted text\"", "<ErrStr>[Error: 1]\"quoted text\""},
        {1, 1, ">>>>", "<ErrStr>[Error: 1]%3E%3E%3E%3E"},
        {1, 3, "", "<ErrStr>[Error: 3]"},
        /* 编码不裁剪描述两端空白 */
        {1, 1, "  pad  ", "<ErrStr>[Error: 1]  pad  "},
        {0, 1, "\tlead\n", "<ErrStr>[Warning: 1]%09lead%0A"},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        expect_error_encode(cases[i].status, cases[i].code, cases[i].source,
                            cases[i].expected);
    }
}

static void test_errorstr_encode_code_range(void)
{
    static const int64_t bad_codes[] = {
        -2147483649LL, 2147483648LL, 1099511627776LL, -1099511627776LL,
        INT64_MIN, INT64_MAX
    };
    size_t i;

    for (i = 0; i < sizeof(bad_codes) / sizeof(bad_codes[0]); ++i) {
        expect_error_encode_reject(1, bad_codes[i], "x");
        expect_error_encode_reject(0, bad_codes[i], "x");
    }

    /* I32 边界可编码并解码 */
    expect_error_encode(1, -2147483648LL, "x", "<ErrStr>[Error: -2147483648]x");
    expect_error_encode(1, 2147483647LL, "x", "<ErrStr>[Error: 2147483647]x");
    expect_error_decode("<ErrStr>[Error: -2147483648]x", 1, -2147483648LL, "x");
    expect_error_decode("<ErrStr>[Error: 2147483647]x", 1, 2147483647LL, "x");
}

static void test_errorstr_decode_samples(void)
{
    static const struct {
        const char *argument;
        int status;
        int64_t code;
        const char *source;
    } cases[] = {
        /* labview_errstr_samples.ARGUMENT_TO_ERROR */
        {"<ErrStr>[Error: -1]plain", 1, -1, "plain"},
        {"<ErrStr>[Warning: 42]warn", 0, 42, "warn"},
        {"<ErrStr>[Error: 0]x", 1, 0, "x"},
        {"", 0, 0, ""},
        {"plain text", 1, 0, "plain text"},
        {"<ErrStr>[error: 5]lower", 1, 5, "lower"},
        {"<errstr>[Error: -1]a%2Cb", 1, -1, "a,b"},
        {"<ErrStr>[Error: 5]", 1, 5, ""},
        {"<ErrStr>[Error:5]no space", 1, 5, "no space"},
        {"<ErrStr>[Error: abc]x", 1, 0, "[Error: abc]x"},
        {"<ErrStr>[Error: 5]100%25", 1, 5, "100%"},
        {"<HEXSTR>2600", 1, 0, "<HEXSTR>2600"},
        {"<ErrStr>[Error: 1][inner]rest", 1, 1, "[inner]rest"},
        {"<ErrStr>[Warning: -7]neg", 0, -7, "neg"},
        {"<ErrStr>[Error: 2147483647]big", 1, 2147483647LL, "big"},
        {"<ErrStr>[Error: 2147483648]overflow", 1, 2147483647LL, "overflow"},
        {"[Error: 5]no marker", 1, 5, "no marker"},
        {"<ErrStr>[Error: 1]a%2D%3Eb", 1, 1, "a->b"},
        {"<ErrStr>[Error: 1]a%09b", 1, 1, "a\tb"},
        {"<HEXSTR>[Error: 1]x", 1, 0, "<HEXSTR>[Error: 1]x"},
        {"<SAFESTR>[Error: 1]x", 1, 0, "[Error: 1]x"},
        {"<Anything>[Error: 1]x", 1, 0, "<Anything>[Error: 1]x"},
        {"<ErrStr>xx[Error: 5]y", 1, 0, "xx[Error: 5]y"},
        {"xx[Error: 5]y", 1, 0, "xx[Error: 5]y"},
        {"<ErrStr[Error: 5]y", 1, 0, "<ErrStr[Error: 5]y"},
        {"<ErrStr>[Error: 5y", 1, 0, "[Error: 5y"},
        {"<ErrStr>\r\n[Error: 5]y", 1, 5, "y"},
        {"<ErrStr>[[Error: 5]]y", 1, 0, "[[Error: 5]]y"},
        {"<ErrStr>[Error: -0]y", 1, 0, "y"},
        {"<ErrStr>[Error: -2147483649]y", 1, -2147483648LL, "y"},
        {"<ErrStr>[: 5]y", 1, 0, "[: 5]y"},
        {"<ErrStr>[Err:or: 5]y", 1, 0, "[Err:or: 5]y"},
        {"<ErrStr>[Error: 5 ]y", 1, 0, "[Error: 5 ]y"},
        {"<ErrStr>[Error:   5]y", 1, 5, "y"},
        {"<ErrStr>[Error 5]y", 1, 0, "[Error 5]y"},
        {"<errstr>plain text", 1, 0, "plain text"},
        {"<ErrStr>[WARNING: 1]w", 0, 1, "w"},
        /* labview_errstr_samples.ARGUMENT_TO_ERROR_BYTES */
        {"<ErrStr>[Error: 1]a%41b", 1, 1, "a%41b"},
        {"<ErrStr>[Error: 1]a%20b", 1, 1, "a%20b"},
        {"<ErrStr>[Error: 1]a%2cb", 1, 1, "a%2cb"},
        {"<ErrStr>[Error: 1]a%C3%A9b", 1, 1, "a%C3%A9b"},
        {"<ErrStr>[Error: 1]a%0D%0Ab", 1, 1, "a\r\nb"},
        {"<ErrStr>[Error: 1]a%252Cb", 1, 1, "a%2Cb"},
        {"<ErrStr>[Error: 1]", 1, 1, ""},
        {"<ErrStr>[warning: 3]w", 0, 3, "w"},
        {"<ErrStr>[ERROR: 3]e", 1, 3, "e"},
        {"<ErrStr>[Notice: 3]n", 1, 3, "n"},
        {"<ErrStr>[ Error : 3 ]s", 1, 0, "[ Error : 3 ]s"},
        {"<ErrStr>[Error: +3]p", 1, 3, "p"},
        {"<ErrStr>", 1, 0, ""},
        {"   ", 0, 0, ""},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        expect_error_decode(cases[i].argument, cases[i].status,
                            cases[i].code, cases[i].source);
    }

    /* 类型标记可省略，标记比较不区分大小写 */
    expect_error_decode("[Error: -1]plain", 1, -1, "plain");
    expect_error_decode("<ERRSTR>[Warning: 2]w", 0, 2, "w");

    /* 额外空白/换行/制表符与饱和边界 */
    expect_error_decode("\t\r\n", 0, 0, "");
    expect_error_decode("<ErrStr>[Error: 999999999999999999999999999]huge", 1,
                        2147483647LL, "huge");
    expect_error_decode("<ErrStr>[Error: -999999999999999999999999999]huge",
                        1, -2147483648LL, "huge");
    expect_error_decode("<ErrStr>[Warning: -2147483649]w", 0,
                        -2147483648LL, "w");
    expect_error_decode("<ErrStr>[Warning: 2147483648]w", 0, 2147483647LL, "w");
    expect_error_decode("<ErrStr>[Error: 5]line1\r\nline2", 1, 5,
                        "line1\r\nline2");

    {
        csm_arg_error_t error;
        csm_arg_str_view_t null_view = csm_arg_str_view_of(NULL, 0);
        memset(&error, 0, sizeof(error));
        TEST_OK(csm_arg_convert_argument_to_error(null_view, &error));
        TEST_INT_EQ(error.status != 0, 0);
        TEST_INT_EQ((long long)error.code, 0);
        TEST_STR_EQ(csm_arg_str_view_of(error.source.data, error.source.len),
                    "");
        csm_arg_error_free(&error);
    }
}

static void test_errorstr_encode_decode_roundtrip(void)
{
    static const struct {
        int status;
        int64_t code;
        const char *source;
        const char *written;
        int decoded_status;
        int64_t decoded_code;
        const char *decoded_source;
    } cases[] = {
        {1, -1, "plain", "<ErrStr>[Error: -1]plain", 1, -1, "plain"},
        {1, 42, "a,b;c", "<ErrStr>[Error: 42]a%2Cb%3Bc", 1, 42, "a,b;c"},
        {1, 42, "100%", "<ErrStr>[Error: 42]100%25", 1, 42, "100%"},
        {0, 1, "warning text", "<ErrStr>[Warning: 1]warning text", 0, 1,
         "warning text"},
        {1, 7, "line1\r\nline2", "<ErrStr>[Error: 7]line1%0D%0Aline2", 1, 7,
         "line1\r\nline2"},
        {0, 0, "text", "", 0, 0, ""},
        {1, 0, "", "", 0, 0, ""},
        {1, 0, "source", "", 0, 0, ""},
        {0, -2, "neg warning", "<ErrStr>[Warning: -2]neg warning", 0, -2,
         "neg warning"},
        {1, -2147483648LL, "min", "<ErrStr>[Error: -2147483648]min", 1,
         -2147483648LL, "min"},
        {1, 2147483647LL, "max", "<ErrStr>[Error: 2147483647]max", 1,
         2147483647LL, "max"},
        {1, 1, "", "<ErrStr>[Error: 1]", 1, 1, ""},
        {1, 1, "<>", "<ErrStr>[Error: 1]<>", 1, 1, "<>"},
        {1, 1, "a->b", "<ErrStr>[Error: 1]a%2D%3Eb", 1, 1, "a->b"},
        {1, 1, "a\tb", "<ErrStr>[Error: 1]a%09b", 1, 1, "a\tb"},
        {1, 1, "[Error: 5]text", "<ErrStr>[Error: 1][Error: 5]text", 1, 1,
         "[Error: 5]text"},
        {1, 1, "a;b", "<ErrStr>[Error: 1]a%3Bb", 1, 1, "a;b"},
        {1, 1, "C:\\path\\x", "<ErrStr>[Error: 1]C:\\path\\x", 1, 1,
         "C:\\path\\x"},
        {1, 1, "\"quoted text\"", "<ErrStr>[Error: 1]\"quoted text\"", 1, 1,
         "\"quoted text\""},
        {1, 1, ">>>>", "<ErrStr>[Error: 1]%3E%3E%3E%3E", 1, 1, ">>>>"},
        {1, 3, "", "<ErrStr>[Error: 3]", 1, 3, ""},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        csm_arg_str_t written = {NULL, 0};
        csm_arg_error_t decoded;
        memset(&decoded, 0, sizeof(decoded));
        TEST_OK(csm_arg_convert_error_to_argument(cases[i].status,
                                                  cases[i].code,
                                                  sv(cases[i].source),
                                                  &written));
        TEST_STR_EQ(view_of_str(&written), cases[i].written);
        TEST_OK(csm_arg_convert_argument_to_error(view_of_str(&written),
                                                  &decoded));
        TEST_INT_EQ(decoded.status != 0, cases[i].decoded_status != 0);
        TEST_INT_EQ((long long)decoded.code, (long long)cases[i].decoded_code);
        TEST_STR_EQ(csm_arg_str_view_of(decoded.source.data, decoded.source.len),
                    cases[i].decoded_source);
        if (cases[i].code != 0) {
            TEST_INT_EQ(decoded.status != 0, cases[i].status != 0);
            TEST_INT_EQ((long long)decoded.code, (long long)cases[i].code);
            TEST_STR_EQ(
                csm_arg_str_view_of(decoded.source.data, decoded.source.len),
                cases[i].source);
        }
        csm_arg_error_free(&decoded);
        csm_arg_str_free(&written);
    }
}

static void test_errorstr_whitespace_and_safestr_marker(void)
{
    static const struct {
        const char *source;
        const char *expected;
    } trim_cases[] = {
        {"  lead", "lead"},
        {"\nlead", "lead"},
        {"\ttab", "tab"},
        {"tail  ", "tail"},
        {"", ""},
    };
    static const struct {
        const char *argument;
        const char *source;
    } marker_cases[] = {
        {"<SAFESTR>  lead  ", "  lead"},
        {"<SAFESTR>tail  ", "tail"},
        {"<SAFESTR>   ", ""},
        {"<SAFESTR>", ""},
        {"<SafeStr>a%2Cb", "a,b"},
        {"<SAFESTR>a%09b", "a\tb"},
        {"<SAFESTR>a%0D%0Ab", "a\r\nb"},
        {"<SAFESTR>%2D%3E", "->"},
        {"<SAFESTR>10%25", "10%"},
        {"<SAFESTR>x%41y", "x%41y"},
        {"<SAFESTR>%252C", "%2C"},
        {"<SAFESTR>%25%41", "%%41"},
    };
    static const char *const roundtrip_sources[] = {
        "", "plain", "a,b;c", "100%", "line1\r\nline2", "中文描述"
    };
    size_t i;

    for (i = 0; i < sizeof(trim_cases) / sizeof(trim_cases[0]); ++i) {
        csm_arg_str_t encoded = {NULL, 0};
        csm_arg_error_t decoded;
        memset(&decoded, 0, sizeof(decoded));
        TEST_OK(csm_arg_convert_error_to_argument(1, -11,
                                                  sv(trim_cases[i].source),
                                                  &encoded));
        TEST_OK(csm_arg_convert_argument_to_error(view_of_str(&encoded),
                                                  &decoded));
        TEST_INT_EQ(decoded.status != 0, 1);
        TEST_INT_EQ((long long)decoded.code, -11);
        TEST_STR_EQ(csm_arg_str_view_of(decoded.source.data, decoded.source.len),
                    trim_cases[i].expected);
        csm_arg_error_free(&decoded);
        csm_arg_str_free(&encoded);
    }

    expect_error_decode("<ErrStr>[Error: 5]  padded  ", 1, 5, "padded");
    expect_error_decode("<ErrStr>[Error: 5]\t\nx\t\n", 1, 5, "x");

    for (i = 0; i < sizeof(marker_cases) / sizeof(marker_cases[0]); ++i) {
        expect_error_decode(marker_cases[i].argument, 1, 0,
                            marker_cases[i].source);
    }

    for (i = 0;
         i < sizeof(roundtrip_sources) / sizeof(roundtrip_sources[0]); ++i) {
        csm_arg_str_t encoded = {NULL, 0};
        csm_arg_error_t decoded;
        memset(&decoded, 0, sizeof(decoded));
        TEST_OK(csm_arg_convert_error_to_argument(1, -42,
                                                  sv(roundtrip_sources[i]),
                                                  &encoded));
        TEST_OK(csm_arg_convert_argument_to_error(view_of_str(&encoded),
                                                  &decoded));
        TEST_INT_EQ(decoded.status != 0, 1);
        TEST_INT_EQ((long long)decoded.code, -42);
        TEST_STR_EQ(csm_arg_str_view_of(decoded.source.data, decoded.source.len),
                    roundtrip_sources[i]);
        csm_arg_error_free(&decoded);
        csm_arg_str_free(&encoded);
    }
}

int main(void)
{
    test_protocol_argument_type();
    test_protocol_split();
    test_protocol_split_aliases_input();

    test_c_strlen();
    test_c_strcpy_basic();
    test_c_strcpy_large();

    test_safestr_keyword_table();
    test_safestr_make_samples();
    test_safestr_revert_samples();
    test_safestr_make_revert_cases();
    test_safestr_roundtrip_and_specials();
    test_safestr_null_and_ignore();

    test_errorstr_encode_samples();
    test_errorstr_encode_code_range();
    test_errorstr_decode_samples();
    test_errorstr_encode_decode_roundtrip();
    test_errorstr_whitespace_and_safestr_marker();

    return TEST_SUMMARY();
}
