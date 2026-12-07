#include "breeze.h"
#include "unity.h"

void setUp(void)
{
}

void tearDown(void)
{
}

static void test_version(void)
{
    TEST_ASSERT_EQUAL_STRING(
        BREEZE_VERSION_STRING,
        breeze_version()
    );
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_version);

    return UNITY_END();
}
