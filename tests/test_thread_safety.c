#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "test_util.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#include <sched.h>
#endif

typedef void (*test_thread_fn)(void *);

typedef struct test_thread_start {
    test_thread_fn function;
    void *argument;
} test_thread_start_t;

#if defined(_WIN32)
typedef HANDLE test_thread_handle_t;
typedef volatile LONG test_atomic_counter_t;

static DWORD WINAPI test_thread_entry(LPVOID parameter)
{
    test_thread_start_t *start = (test_thread_start_t *)parameter;
    test_thread_fn function = start->function;
    void *argument = start->argument;
    free(start);
    function(argument);
    return 0;
}

static int test_thread_spawn(test_thread_handle_t *handle, test_thread_fn function,
                             void *argument)
{
    test_thread_start_t *start = (test_thread_start_t *)malloc(sizeof(*start));
    HANDLE created;
    if (start == NULL) {
        return 0;
    }
    start->function = function;
    start->argument = argument;
    created = CreateThread(NULL, 0, test_thread_entry, start, 0, NULL);
    if (created == NULL) {
        free(start);
        return 0;
    }
    *handle = created;
    return 1;
}

static void test_thread_join(test_thread_handle_t handle)
{
    WaitForSingleObject(handle, INFINITE);
    CloseHandle(handle);
}

static long test_atomic_add(test_atomic_counter_t *counter, long value)
{
    return (long)InterlockedExchangeAdd(counter, (LONG)value) + value;
}

static long test_atomic_load(test_atomic_counter_t *counter)
{
    return (long)InterlockedCompareExchange(counter, 0, 0);
}

static void test_thread_yield(void)
{
    Sleep(0);
}
#else
typedef pthread_t test_thread_handle_t;
typedef volatile int test_atomic_counter_t;

static void *test_thread_entry(void *parameter)
{
    test_thread_start_t *start = (test_thread_start_t *)parameter;
    test_thread_fn function = start->function;
    void *argument = start->argument;
    free(start);
    function(argument);
    return NULL;
}

static int test_thread_spawn(test_thread_handle_t *handle, test_thread_fn function,
                             void *argument)
{
    test_thread_start_t *start = (test_thread_start_t *)malloc(sizeof(*start));
    int result;
    if (start == NULL) {
        return 0;
    }
    start->function = function;
    start->argument = argument;
    result = pthread_create(handle, NULL, test_thread_entry, start);
    if (result != 0) {
        free(start);
        return 0;
    }
    return 1;
}

static void test_thread_join(test_thread_handle_t handle)
{
    (void)pthread_join(handle, NULL);
}

static long test_atomic_add(test_atomic_counter_t *counter, long value)
{
    return (long)__atomic_add_fetch(counter, (int)value, __ATOMIC_SEQ_CST);
}

static long test_atomic_load(test_atomic_counter_t *counter)
{
    return (long)__atomic_load_n(counter, __ATOMIC_SEQ_CST);
}

static void test_thread_yield(void)
{
    sched_yield();
}
#endif

static int test_same_view(csm_arg_str_view_t left, csm_arg_str_view_t right)
{
    return left.len == right.len &&
           (left.len == 0 || memcmp(left.data, right.data, left.len) == 0);
}

/* ---- csm_arg_last_error(): per-thread storage ---- */

#define LE_THREADS 8
#define LE_ROUNDS 200

static const char *const g_le_expected_messages[LE_THREADS] = {
    "HEXSTR 参数内容为空",
    "HEXSTR 参数不是合法的十六进制字符串",
    "无法识别的布尔字符串",
    "无法识别的整数文本",
    "无法识别的浮点字符串",
    "无法识别的时间戳文本",
    "枚举类型没有可匹配的枚举项",
    "不在支持范围",
};

typedef struct le_context {
    int index;
    int failed;
} le_context_t;

static test_atomic_counter_t g_le_arrivals;

static csm_arg_status_t test_trigger_failure(int kind)
{
    csm_arg_str_t text = {NULL, 0};
    csm_arg_hexstr_result_t hex = {NULL, NULL, NULL, 0};
    csm_arg_value_t *value = NULL;
    csm_arg_type_t *type = NULL;
    csm_arg_status_t status = CSM_ARG_OK;

    switch (kind) {
    case 0:
        status = csm_arg_convert_hexstr_to_data(csm_arg_str_view_cstr(""), 0, &hex);
        csm_arg_hexstr_result_free(&hex);
        break;
    case 1:
        status = csm_arg_convert_hexstr_to_data(csm_arg_str_view_cstr("<HEXSTR>ZZ"), 0,
                                                &hex);
        csm_arg_hexstr_result_free(&hex);
        break;
    case 2:
        type = csm_arg_type_boolean();
        status = csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr("not-a-bool"), type, NULL, &value);
        break;
    case 3:
        type = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
        status = csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr("x"), type, NULL, &value);
        break;
    case 4:
        type = csm_arg_type_numeric(CSM_ARG_TYPE_DBL);
        status = csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr("abc"), type, NULL, &value);
        break;
    case 5:
        type = csm_arg_type_timestamp();
        status = csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr("not-a-time"), type, NULL, &value);
        break;
    case 6: {
        const csm_arg_str_view_t no_items = {NULL, 0};
        type = csm_arg_type_enum(CSM_ARG_TYPE_ENUM_U8, &no_items, 0);
        status = csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr("x"), type, NULL, &value);
        break;
    }
    case 7:
        type = csm_arg_type_numeric(CSM_ARG_TYPE_EXT);
        value = csm_arg_value_float(1.5);
        status = csm_arg_convert_data_to_api_string_arguments(value, type, &text);
        break;
    default:
        status = CSM_ARG_ERROR_INVALID_ARGUMENT;
        break;
    }

    csm_arg_value_release(value);
    csm_arg_type_release(type);
    csm_arg_str_free(&text);
    return status;
}

static void le_thread(void *argument)
{
    le_context_t *context = (le_context_t *)argument;
    int round;

    for (round = 0; round < LE_ROUNDS; ++round) {
        csm_arg_status_t status = test_trigger_failure(context->index);
        long target = (long)(round + 1) * LE_THREADS;
        const char *message;
        if (status != CSM_ARG_ERROR_FORMAT) {
            context->failed = 1;
        }
        (void)test_atomic_add(&g_le_arrivals, 1);
        while (test_atomic_load(&g_le_arrivals) < target) {
            test_thread_yield();
        }
        message = csm_arg_last_error();
        if (message == NULL ||
            strstr(message, g_le_expected_messages[context->index]) == NULL) {
            context->failed = 1;
        }
    }
}

static void test_last_error_thread_local(void)
{
    test_thread_handle_t handles[LE_THREADS];
    le_context_t contexts[LE_THREADS];
    int started[LE_THREADS];
    int index;
    csm_arg_str_t type_name = {NULL, 0};

    g_le_arrivals = 0;
    for (index = 0; index < LE_THREADS; ++index) {
        contexts[index].index = index;
        contexts[index].failed = 0;
        started[index] = test_thread_spawn(&handles[index], le_thread, &contexts[index]);
        TEST_CHECK(started[index]);
    }
    for (index = 0; index < LE_THREADS; ++index) {
        if (started[index]) {
            test_thread_join(handles[index]);
            TEST_CHECK_MSG(contexts[index].failed == 0,
                           "thread %d saw another thread's last_error", index);
        }
    }

    /* A successful call does not clear the calling thread's last message. */
    TEST_FORMAT_ERROR(test_trigger_failure(0));
    TEST_STR_EQ(csm_arg_str_view_cstr(csm_arg_last_error()), "HEXSTR 参数内容为空");
    TEST_OK(csm_arg_argument_type(csm_arg_str_view_cstr("<SafeStr>a%2Cb"), &type_name));
    csm_arg_str_free(&type_name);
    TEST_STR_EQ(csm_arg_str_view_cstr(csm_arg_last_error()), "HEXSTR 参数内容为空");
}

/* ---- Atomic reference counting of shared immutable objects ---- */

#define RC_THREADS 8
#define RC_OUTER 100
#define RC_INNER 100

typedef struct rc_context {
    csm_arg_type_t *shared_type;
    csm_arg_value_t *shared_value;
    int failed;
} rc_context_t;

static void rc_thread(void *argument)
{
    rc_context_t *context = (rc_context_t *)argument;
    int outer;
    int inner;

    for (outer = 0; outer < RC_OUTER; ++outer) {
        csm_arg_type_t *type = csm_arg_type_retain(context->shared_type);
        csm_arg_value_t *value = csm_arg_value_retain(context->shared_value);
        csm_arg_str_t hex = {NULL, 0};
        csm_arg_str_t reencoded = {NULL, 0};
        csm_arg_hexstr_result_t decoded = {NULL, NULL, NULL, 0};

        if (type == NULL || value == NULL) {
            context->failed = 1;
        } else if (csm_arg_convert_data_to_hexstr(value, type, NULL, 0, &hex) !=
                   CSM_ARG_OK) {
            context->failed = 1;
        } else if (csm_arg_convert_hexstr_to_data(
                       csm_arg_str_view_of(hex.data, hex.len), 1, &decoded) != CSM_ARG_OK) {
            context->failed = 1;
        } else if (csm_arg_convert_data_to_hexstr(decoded.value, decoded.type, NULL, 0,
                                                  &reencoded) != CSM_ARG_OK) {
            context->failed = 1;
        } else if (!test_same_view(csm_arg_str_view_of(hex.data, hex.len),
                                   csm_arg_str_view_of(reencoded.data, reencoded.len))) {
            context->failed = 1;
        }
        csm_arg_hexstr_result_free(&decoded);
        csm_arg_str_free(&hex);
        csm_arg_str_free(&reencoded);
        csm_arg_value_release(value);
        csm_arg_type_release(type);

        for (inner = 0; inner < RC_INNER; ++inner) {
            csm_arg_type_t *copy_type = csm_arg_type_copy(context->shared_type);
            csm_arg_value_t *copy_value = csm_arg_value_retain(context->shared_value);
            csm_arg_value_release(copy_value);
            csm_arg_type_release(copy_type);
        }
    }
}

static void test_atomic_refcounts(void)
{
    test_thread_handle_t handles[RC_THREADS];
    rc_context_t contexts[RC_THREADS];
    int started[RC_THREADS];
    csm_arg_type_t *int_type;
    csm_arg_type_t *shared_type;
    csm_arg_value_t *shared_value;
    int index;
    int values[3] = {1, 2, 3};

    int_type = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    shared_type = csm_arg_type_array(int_type, 1);
    csm_arg_type_release(int_type);
    shared_value = csm_arg_value_array();
    TEST_CHECK(shared_type != NULL);
    TEST_CHECK(shared_value != NULL);
    for (index = 0; index < 3; ++index) {
        csm_arg_value_t *item = csm_arg_value_int(values[index]);
        TEST_OK(csm_arg_value_array_append(shared_value, item));
        csm_arg_value_release(item);
    }

    for (index = 0; index < RC_THREADS; ++index) {
        contexts[index].shared_type = shared_type;
        contexts[index].shared_value = shared_value;
        contexts[index].failed = 0;
        started[index] = test_thread_spawn(&handles[index], rc_thread, &contexts[index]);
        TEST_CHECK(started[index]);
    }
    for (index = 0; index < RC_THREADS; ++index) {
        if (started[index]) {
            test_thread_join(handles[index]);
            TEST_CHECK_MSG(contexts[index].failed == 0, "thread %d codec mismatch", index);
        }
    }

    csm_arg_value_release(shared_value);
    csm_arg_type_release(shared_type);
}

/* ---- Concurrent codecs and local-time conversions ---- */

#define CODEC_THREADS 8
#define CODEC_LOOPS 200

typedef struct codec_context {
    csm_arg_type_t *timestamp_type;
    csm_arg_type_t *array_type;
    csm_arg_timestamp_t expected_timestamp;
    int failed;
} codec_context_t;

static void codec_thread(void *argument)
{
    codec_context_t *context = (codec_context_t *)argument;
    csm_arg_type_t *array_type = csm_arg_type_retain(context->array_type);
    csm_arg_value_t *array_value = csm_arg_value_array();
    int index;

    if (array_value != NULL) {
        for (index = 0; index < 3; ++index) {
            csm_arg_value_t *item = csm_arg_value_int(index + 1);
            if (item == NULL ||
                csm_arg_value_array_append(array_value, item) != CSM_ARG_OK) {
                context->failed = 1;
            }
            csm_arg_value_release(item);
        }
    } else {
        context->failed = 1;
    }

    for (index = 0; index < CODEC_LOOPS; ++index) {
        csm_arg_value_t *decoded = NULL;
        csm_arg_str_t text = {NULL, 0};
        csm_arg_status_t status;

        status = csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr("2023-10-11 22:54:33(%<%Y-%m-%d %H:%M:%S>T)"),
            context->timestamp_type, NULL, &decoded);
        if (status != CSM_ARG_OK) {
            context->failed = 1;
        } else {
            const csm_arg_timestamp_t *stamp = csm_arg_value_timestamp_get(decoded);
            if (stamp == NULL || stamp->seconds != context->expected_timestamp.seconds ||
                stamp->fraction != context->expected_timestamp.fraction) {
                context->failed = 1;
            }
        }
        csm_arg_value_release(decoded);

        decoded = NULL;
        status = csm_arg_convert_api_string_arguments_to_data(
            csm_arg_str_view_cstr("2023-10-11T14:54:33Z"), context->timestamp_type, NULL,
            &decoded);
        if (status != CSM_ARG_OK) {
            context->failed = 1;
        } else {
            const csm_arg_timestamp_t *stamp = csm_arg_value_timestamp_get(decoded);
            if (stamp == NULL || stamp->seconds != context->expected_timestamp.seconds ||
                stamp->fraction != context->expected_timestamp.fraction) {
                context->failed = 1;
            }
        }
        csm_arg_value_release(decoded);

        if (array_value != NULL && array_type != NULL) {
            csm_arg_value_t *roundtrip = NULL;
            status = csm_arg_convert_data_to_api_string_arguments(array_value, array_type,
                                                                  &text);
            if (status != CSM_ARG_OK || !test_view_eq(
                                             csm_arg_str_view_of(text.data, text.len),
                                             "[1,2,3]")) {
                context->failed = 1;
            }
            if (status == CSM_ARG_OK) {
                status = csm_arg_convert_api_string_arguments_to_data(
                    csm_arg_str_view_of(text.data, text.len), array_type, array_value,
                    &roundtrip);
                if (status != CSM_ARG_OK || roundtrip == NULL ||
                    csm_arg_value_array_count(roundtrip) != 3u) {
                    context->failed = 1;
                }
            }
            csm_arg_value_release(roundtrip);
            csm_arg_str_free(&text);
        }
    }

    csm_arg_value_release(array_value);
    csm_arg_type_release(array_type);
}

static void test_concurrent_codecs(void)
{
    test_thread_handle_t handles[CODEC_THREADS];
    codec_context_t contexts[CODEC_THREADS];
    int started[CODEC_THREADS];
    csm_arg_type_t *timestamp_type;
    csm_arg_type_t *int_type;
    csm_arg_type_t *array_type;
    csm_arg_value_t *baseline = NULL;
    csm_arg_timestamp_t expected = {0, 0};
    int index;

    timestamp_type = csm_arg_type_timestamp();
    int_type = csm_arg_type_numeric(CSM_ARG_TYPE_I32);
    array_type = csm_arg_type_array(int_type, 1);
    csm_arg_type_release(int_type);
    TEST_CHECK(timestamp_type != NULL);
    TEST_CHECK(array_type != NULL);

    TEST_OK(csm_arg_convert_api_string_arguments_to_data(
        csm_arg_str_view_cstr("2023-10-11 22:54:33(%<%Y-%m-%d %H:%M:%S>T)"),
        timestamp_type, NULL, &baseline));
    TEST_CHECK(baseline != NULL && csm_arg_value_timestamp_get(baseline) != NULL);
    if (baseline != NULL && csm_arg_value_timestamp_get(baseline) != NULL) {
        expected = *csm_arg_value_timestamp_get(baseline);
    }
    csm_arg_value_release(baseline);

    for (index = 0; index < CODEC_THREADS; ++index) {
        contexts[index].timestamp_type = timestamp_type;
        contexts[index].array_type = array_type;
        contexts[index].expected_timestamp = expected;
        contexts[index].failed = 0;
        started[index] = test_thread_spawn(&handles[index], codec_thread, &contexts[index]);
        TEST_CHECK(started[index]);
    }
    for (index = 0; index < CODEC_THREADS; ++index) {
        if (started[index]) {
            test_thread_join(handles[index]);
            TEST_CHECK_MSG(contexts[index].failed == 0, "thread %d codec mismatch", index);
        }
    }

    csm_arg_type_release(array_type);
    csm_arg_type_release(timestamp_type);
}

static void test_pin_timezone(void)
{
#if defined(_WIN32) && defined(_MSC_VER)
    _putenv_s("TZ", "CST-8");
    _tzset();
#elif defined(_WIN32)
    _putenv("TZ=CST-8");
    _tzset();
#else
    setenv("TZ", "CST-8", 1);
    tzset();
#endif
}

int main(void)
{
    test_pin_timezone();
    test_last_error_thread_local();
    test_atomic_refcounts();
    test_concurrent_codecs();
    return TEST_SUMMARY();
}
