#ifndef OCC_TEST_CHECK_H
#define OCC_TEST_CHECK_H

#define CHECK(expected, actual) \
    do { \
        if ((expected) != (actual)) \
            return __LINE__; \
    } while (0)

#define CHECK_TEXT(expected, actual) \
    do { \
        char expected_text[] = expected; \
        char actual_text[] = actual; \
        CHECK(sizeof(expected_text), sizeof(actual_text)); \
        for (unsigned int char_index = 0; char_index < sizeof(expected_text); char_index++) \
            CHECK(expected_text[char_index], actual_text[char_index]); \
    } while (0)

#endif
