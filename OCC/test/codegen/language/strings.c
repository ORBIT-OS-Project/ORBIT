#include "../check.h"

int main(void)
{
    {
        char text[] = "";
        CHECK(0, text[0]);
    }
    CHECK(1, sizeof(""));
    {
        char text[] = "abc";
        CHECK(97, text[0]);
    }
    {
        char text[] = "abc";
        CHECK(98, text[1]);
    }
    {
        char text[] = "abc";
        CHECK(99, text[2]);
    }
    {
        char text[] = "abc";
        CHECK(0, text[3]);
    }
    CHECK(4, sizeof("abc"));
    {
        char text[] = "\a";
        CHECK(7, text[0]);
    }
    {
        char text[] = "\b";
        CHECK(8, text[0]);
    }
    {
        char text[] = "\t";
        CHECK(9, text[0]);
    }
    {
        char text[] = "\n";
        CHECK(10, text[0]);
    }
    {
        char text[] = "\v";
        CHECK(11, text[0]);
    }
    {
        char text[] = "\f";
        CHECK(12, text[0]);
    }
    {
        char text[] = "\r";
        CHECK(13, text[0]);
    }
    {
        char text[] = "\e";
        CHECK(27, text[0]);
    }
    {
        char text[] = "\j";
        CHECK(106, text[0]);
    }
    {
        char text[] = "\k";
        CHECK(107, text[0]);
    }
    {
        char text[] = "\l";
        CHECK(108, text[0]);
    }
    {
        char text[] = "\ax\ny";
        CHECK(7, text[0]);
    }
    {
        char text[] = "\ax\ny";
        CHECK(120, text[1]);
    }
    {
        char text[] = "\ax\ny";
        CHECK(10, text[2]);
    }
    {
        char text[] = "\ax\ny";
        CHECK(121, text[3]);
    }
    {
        char text[] = "\0";
        CHECK(0, text[0]);
    }
    {
        char text[] = "\20";
        CHECK(16, text[0]);
    }
    {
        char text[] = "\101";
        CHECK(65, text[0]);
    }
    {
        char text[] = "\1500";
        CHECK(104, text[0]);
    }
    {
        char text[] = "\x00";
        CHECK(0, text[0]);
    }
    {
        char text[] = "\x77";
        CHECK(119, text[0]);
    }
    CHECK(
        7,
        sizeof("abc"
               "def"));
    CHECK(
        9,
        sizeof("abc"
               "d"
               "efgh"));
    CHECK(
        16,
        sizeof(L"abc"
               ""));
    CHECK(
        28,
        sizeof(L"abc"
               "def"));
    CHECK(
        28,
        sizeof(L"abc"
               L"def"));
    CHECK(
        14,
        sizeof(u"abc"
               "def"));
    CHECK(
        14,
        sizeof(u"abc"
               u"def"));
    {
        int text[] = L"abc"
                     "def";
        CHECK(L'a', text[0]);
    }
    {
        int text[] = L"abc"
                     "def";
        CHECK(L'd', text[3]);
    }
    {
        int text[] = L"abc"
                     "def";
        CHECK(L'\0', text[6]);
    }
    {
        unsigned short text[] = u"abc"
                                "def";
        CHECK(u'a', text[0]);
    }
    {
        unsigned short text[] = u"abc"
                                "def";
        CHECK(u'd', text[3]);
    }
    {
        unsigned short text[] = u"abc"
                                "def";
        CHECK(u'\0', text[6]);
    }
    {
        int text[] = "あ"
                     L"";
        CHECK(L'あ', text[0]);
    }
    {
        int text[] = "\343\201\202"
                     L"";
        CHECK(0343, text[0]);
    }
    {
        int text[] = "\343\201\202"
                     L"";
        CHECK(0201, text[1]);
    }
    {
        int text[] = "\343\201\202"
                     L"";
        CHECK(0202, text[2]);
    }
    {
        int text[] = "\343\201\202"
                     L"";
        CHECK(0, text[3]);
    }
    {
        int text[] = "a"
                     "b"
                     L"c";
        CHECK(L'a', text[0]);
    }
    {
        int text[] = "a"
                     "b"
                     L"c";
        CHECK(L'b', text[1]);
    }
    {
        int text[] = "a"
                     "b"
                     L"c";
        CHECK(L'c', text[2]);
    }
    {
        int text[] = "a"
                     "b"
                     L"c";
        CHECK(0, text[3]);
    }
    return 0;
}
