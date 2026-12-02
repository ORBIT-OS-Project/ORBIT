#include "../check.h"

typedef unsigned short char16_t;
typedef unsigned int char32_t;
typedef int wchar_t;

int main(void)
{
    CHECK(4, sizeof(L'\0'));
    CHECK(97, L'a');
    CHECK(-1, L'\xffffffff' >> 31);
    CHECK(946, L'β');
    CHECK(12354, L'あ');
    CHECK(127843, L'🍣');
    CHECK(2, sizeof(u'\0'));
    CHECK(1, u'\xffff' >> 15);
    CHECK(97, u'a');
    CHECK(946, u'β');
    CHECK(12354, u'あ');
    CHECK(62307, u'🍣');
    CHECK(4, sizeof(U'\0'));
    CHECK(1, U'\xffffffff' >> 31);
    CHECK(97, U'a');
    CHECK(946, U'β');
    CHECK(12354, U'あ');
    CHECK(127843, U'🍣');
    CHECK(4, sizeof(u8"abc"));
    CHECK(2, sizeof(u""));
    CHECK(10, sizeof(u"\xffzzz"));
    {
        char16_t text[] = u"βb";
        CHECK(u'β', text[0]);
    }
    {
        char16_t text[] = u"βb";
        CHECK(u'b', text[1]);
    }
    {
        char16_t text[] = u"βb";
        CHECK(0, text[2]);
    }
    CHECK(4, sizeof(U""));
    CHECK(20, sizeof(U"\xffzzz"));
    {
        char32_t text[] = U"βb";
        CHECK(u'β', text[0]);
    }
    {
        char32_t text[] = U"βb";
        CHECK(u'b', text[1]);
    }
    {
        char32_t text[] = U"βb";
        CHECK(0, text[2]);
    }
    {
        char32_t text[] = U"\xffffffff";
        CHECK(1, text[0] >> 31);
    }
    CHECK(4, sizeof(L""));
    CHECK(20, sizeof(L"\xffzzz"));
    {
        wchar_t text[] = L"βb";
        CHECK(u'β', text[0]);
    }
    {
        wchar_t text[] = L"βb";
        CHECK(u'b', text[1]);
    }
    {
        wchar_t text[] = L"βb";
        CHECK(0, text[2]);
    }
    {
        wchar_t text[] = L"\xffffffff";
        CHECK(-1, text[0] >> 31);
    }
    {
        char16_t x[] = u"αβ";
        CHECK(u'α', x[0]);
    }
    {
        char16_t x[] = u"αβ";
        CHECK(u'β', x[1]);
    }
    {
        char16_t x[] = u"αβ";
        CHECK(6, sizeof(x));
    }
    {
        char32_t x[] = U"🤔x";
        CHECK(U'🤔', x[0]);
    }
    {
        char32_t x[] = U"🤔x";
        CHECK(U'x', x[1]);
    }
    {
        char32_t x[] = U"🤔x";
        CHECK(12, sizeof(x));
    }
    {
        wchar_t x[] = L"🤔x";
        CHECK(L'🤔', x[0]);
    }
    {
        wchar_t x[] = L"🤔x";
        CHECK(L'x', x[1]);
    }
    {
        wchar_t x[] = L"🤔x";
        CHECK(12, sizeof(x));
    }
    {
        int あβ0¾= 3;
        CHECK(3, あβ0¾);
    }
    {
        int $$$ = 5;
        CHECK(5, $$$);
    }
    return 0;
}
