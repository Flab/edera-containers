//
// edera - tests for edera/strings: kstring, xstring, dstring
//

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <type_traits>

#include "edera/strings/kns_string.h"
#include "edera/strings/fix_string.h"
#include "edera/strings/dyn_string.h"

using edera::kstring;
using edera::xstring;
using edera::dstring;



//=====================================================================================
//----KSTRING
//=====================================================================================
TEST(kstring, default_is_empty_and_not_null)
{
    kstring k;
    EXPECT_TRUE(k.empty());
    EXPECT_EQ(k.length(), 0u);
    ASSERT_NE(k.c_str(), nullptr);
    EXPECT_STREQ(k.c_str(), "");
}

TEST(kstring, literal_length)
{
    kstring k{"hello"};
    EXPECT_EQ(k.length(), 5u);
    EXPECT_FALSE(k.empty());
    EXPECT_STREQ(k.c_str(), "hello");
}

TEST(kstring, empty_literal_is_empty)
{
    kstring k{""};
    EXPECT_TRUE(k.empty());
}

TEST(kstring, assign)
{
    kstring k{"a"};
    k = "abc";
    EXPECT_EQ(k.length(), 3u);
    EXPECT_STREQ(k.c_str(), "abc");
}

TEST(kstring, compare_const_and_default)
{
    const kstring a{"abc"}, b{"abc"}, c{"abd"};
    const kstring empty1, empty2;
    EXPECT_TRUE(a == b);      //const operator==
    EXPECT_TRUE(a != c);
    EXPECT_TRUE(empty1 == empty2);
    EXPECT_TRUE(a != empty1);
}

TEST(kstring, constexpr_usable)
{
    constexpr kstring k{"edera"};
    static_assert(k.length() == 5, "");
    static_assert(!k.empty(), "");
}

TEST(kstring_death, array_without_terminator)
{
    static const char raw[3] = {'a', 'b', 'c'};
    EXPECT_DEATH({ kstring k{raw}; (void)k; }, "");
}



//=====================================================================================
//----XSTRING
//=====================================================================================
TEST(xstring, default_is_empty)
{
    xstring<8> s;
    EXPECT_TRUE(s.empty());
    EXPECT_STREQ(s.c_str(), "");
    EXPECT_EQ(xstring<8>::capacity(), 7u);
}

TEST(xstring, holds_exactly_capacity)
{
    xstring<4> s{"abc"};   //N - 1 characters fit
    EXPECT_EQ(s.length(), 3u);
    EXPECT_STREQ(s.c_str(), "abc");
}

TEST(xstring, from_kstring)
{
    xstring<8> s{kstring{"key"}};
    EXPECT_STREQ(s.c_str(), "key");
    s = kstring{"k2"};
    EXPECT_STREQ(s.c_str(), "k2");
}

TEST(xstring, copy_and_assign)
{
    static_assert(std::is_nothrow_copy_constructible<xstring<16>>::value, "");
    static_assert(std::is_nothrow_copy_assignable<xstring<16>>::value, "");
    xstring<16> a{"hello"};
    xstring<16> b{a};
    EXPECT_TRUE(a == b);
    xstring<16> c;
    c = a;
    EXPECT_STREQ(c.c_str(), "hello");
    const auto &alias = c;
    c = alias;   //self-assignment
    EXPECT_STREQ(c.c_str(), "hello");
    c = "x";
    EXPECT_EQ(c.length(), 1u);
}

TEST(xstring, assign_from_own_suffix)
{
    xstring<16> s{"abcdef"};
    s = s.c_str() + 2;   //overlapping source
    EXPECT_STREQ(s.c_str(), "cdef");
    EXPECT_EQ(s.length(), 4u);
}

TEST(xstring, append)
{
    xstring<16> s{"ab"};
    s.append("cd");
    s.append(xstring<16>{"ef"});
    s.append(kstring{"g"});
    EXPECT_STREQ(s.c_str(), "abcdefg");
    EXPECT_EQ(s.length(), 7u);
    s.append(s);   //with itself
    EXPECT_STREQ(s.c_str(), "abcdefgabcdefg");
}

TEST(xstring, append_to_full_capacity)
{
    xstring<5> s{"ab"};
    s.append("cd");   //4 = capacity
    EXPECT_STREQ(s.c_str(), "abcd");
}

TEST(xstring, compare_const)
{
    const xstring<8> a{"abc"}, b{"abc"}, c{"ab"};
    EXPECT_TRUE(a == b);
    EXPECT_TRUE(a != c);
}

TEST(xstring, clear)
{
    xstring<8> s{"abc"};
    s.clear();
    EXPECT_TRUE(s.empty());
    EXPECT_STREQ(s.c_str(), "");
}

TEST(xstring, to_string)
{
    EXPECT_STREQ(xstring<16>::to_string(uint32_t(4294967295u)).c_str(), "4294967295");
    EXPECT_STREQ(xstring<16>::to_string(int32_t(-42)).c_str(), "-42");
    EXPECT_STREQ(xstring<16>::to_string(1.5f).c_str(), "1.500000");
    EXPECT_EQ(xstring<16>::to_string(int32_t(-42)).length(), 3u);
}

TEST(xstring_death, too_long_aborts)
{
    EXPECT_DEATH({ xstring<4> s{"abcd"}; (void)s; }, "");
    EXPECT_DEATH({ xstring<4> s{"ab"}; s.append("cd"); }, "");
    EXPECT_DEATH({ xstring<4> s; s = "abcd"; }, "");
}

TEST(xstring_death, to_string_too_long_aborts)
{
    EXPECT_DEATH({ auto s = xstring<4>::to_string(uint32_t(12345)); (void)s; }, "");
}

TEST(xstring_death, runtime_null_aborts)
{
    const char *volatile p = nullptr;
    EXPECT_DEATH({ xstring<4> s{p}; (void)s; }, "");
}



//=====================================================================================
//----DSTRING
//=====================================================================================
TEST(dstring, default_is_empty)
{
    dstring s;
    EXPECT_TRUE(s.empty());
    EXPECT_EQ(s.length(), 0u);
    EXPECT_EQ(s.capacity(), dstring::k_local_capacity);
    EXPECT_STREQ(s.c_str(), "");   //never nullptr
    EXPECT_NE(s.data(), nullptr);
}

TEST(dstring, short_strings_inside_the_object)
{
    dstring s{"0123456789abcde"};   //15 = k_local_capacity
    auto inside = [](const dstring &d){
        auto p = reinterpret_cast<uintptr_t>(d.c_str()), o = reinterpret_cast<uintptr_t>(&d);
        return p >= o && p < o + sizeof(dstring);
    };
    EXPECT_TRUE(inside(s));
    EXPECT_EQ(s.capacity(), 15u);
    s.append_frw("f");              //16: goes to the heap, x2
    EXPECT_FALSE(inside(s));
    EXPECT_EQ(s.capacity(), 30u);
    EXPECT_STREQ(s.c_str(), "0123456789abcdef");
    s.remove();                     //back inside
    EXPECT_TRUE(inside(s));
    s.reserve(4);
    EXPECT_TRUE(inside(s));
    s.reserve(16);
    EXPECT_FALSE(inside(s));
}

TEST(dstring, move_short)
{
    dstring b;
    {
        dstring a{"short"};
        b = std::move(a);           //bytes copied: b must not point into a
        EXPECT_TRUE(a.empty());
        EXPECT_STREQ(a.c_str(), "");
    }
    EXPECT_STREQ(b.c_str(), "short");
    dstring c{std::move(b)};
    b.append_frw("x");              //the moved-from string is usable
    EXPECT_STREQ(b.c_str(), "x");
    EXPECT_STREQ(c.c_str(), "short");
    EXPECT_EQ(c.length(), 5u);
}

TEST(dstring, construct)
{
    dstring a{"hello"};
    EXPECT_EQ(a.length(), 5u);
    EXPECT_STREQ(a.c_str(), "hello");

    dstring b{kstring{"kk"}};
    EXPECT_STREQ(b.c_str(), "kk");

    dstring c{xstring<8>{"xs"}};   //did not compile: called a missing __allocate
    EXPECT_STREQ(c.c_str(), "xs");
}

TEST(dstring, length_is_not_capacity)
{
    dstring s;
    s.reserve(32);
    EXPECT_EQ(s.length(), 0u);   //length, not capacity
    EXPECT_EQ(s.capacity(), 32u);
    EXPECT_TRUE(s.empty());      //empty after reserve
}

TEST(dstring, copy)
{
    dstring a;
    a.reserve(16);
    a.cat("abc");
    dstring b{a};
    EXPECT_STREQ(b.c_str(), "abc");
    EXPECT_EQ(b.capacity(), 16u);
    EXPECT_NE(b.data(), a.data());

    dstring c{"zz"};
    c = a;
    EXPECT_TRUE(c == a);
    const dstring &alias = c;
    c = alias;   //self-assignment
    EXPECT_STREQ(c.c_str(), "abc");

    dstring empty;
    dstring d{empty};
    EXPECT_TRUE(d.empty());
}

TEST(dstring, move)
{
    dstring a{"a long string, on the heap"};
    const char *buf = a.c_str();
    dstring b{std::move(a)};   //move keeps the string
    EXPECT_STREQ(b.c_str(), "a long string, on the heap");
    EXPECT_EQ(b.c_str(), buf);  //buffer taken, not copied
    EXPECT_TRUE(a.empty());

    dstring c{"old"};
    c = std::move(b);
    EXPECT_EQ(c.c_str(), buf);
    EXPECT_TRUE(b.empty());
    dstring &self = c;
    c = std::move(self);
    EXPECT_STREQ(c.c_str(), "a long string, on the heap");
}

TEST(dstring, assign)
{
    dstring s;
    s = "abc";
    EXPECT_STREQ(s.c_str(), "abc");
    s = kstring{"a much longer string"};
    EXPECT_EQ(s.length(), 20u);
    EXPECT_EQ(s.capacity(), 20u);   //exactly its length
    s = xstring<8>{"short"};
    EXPECT_STREQ(s.c_str(), "short");
    EXPECT_EQ(s.capacity(), 20u);   //a shorter string reuses the memory
    s = s.c_str() + 1;              //from inside itself
    EXPECT_STREQ(s.c_str(), "hort");
    s = "";
    EXPECT_TRUE(s.empty());
}

TEST(dstring, assign_longer_reallocates)
{
    dstring s{"abc"};
    dstring t{"0123456789"};
    s = t.c_str();
    EXPECT_STREQ(s.c_str(), "0123456789");
}

TEST(dstring, reset_keeps_memory)
{
    dstring s{"hello, a long string"};
    char *buf = s.data();
    s.reset();   //memset had swapped arguments
    EXPECT_TRUE(s.empty());
    EXPECT_STREQ(s.c_str(), "");
    EXPECT_EQ(s.data(), buf);
    EXPECT_EQ(s.capacity(), 20u);

    dstring never;
    never.reset();   //never reserved
    EXPECT_TRUE(never.empty());
}

TEST(dstring, remove_frees)
{
    dstring s{"hello, a long string"};
    s.remove();
    EXPECT_TRUE(s.empty());
    EXPECT_EQ(s.capacity(), dstring::k_local_capacity);
    EXPECT_STREQ(s.c_str(), "");
}

TEST(dstring, find)
{
    dstring s{"game engine"};
    EXPECT_TRUE(s.find("eng"));
    EXPECT_FALSE(s.find("xyz"));
    dstring empty;
    EXPECT_FALSE(empty.find("a"));
    EXPECT_TRUE(empty.find(""));
}

TEST(dstring, compare)
{
    const dstring a{"abc"}, b{"abc"}, c{"abd"};
    const dstring e1, e2;
    EXPECT_TRUE(a == b);
    EXPECT_TRUE(a != c);
    EXPECT_TRUE(e1 == e2);
    EXPECT_TRUE(e1 == dstring{""});
    EXPECT_TRUE(a != e1);
}

TEST(dstring, cat_in_reserved_memory)
{
    dstring s;
    s.reserve(20);
    char *buf = s.data();
    s.cat("abc");
    s.cat(dstring{"def"});
    EXPECT_STREQ(s.c_str(), "abcdef");
    EXPECT_EQ(s.length(), 6u);
    EXPECT_EQ(s.data(), buf);   //no reallocation
    s.cat(dstring{});           //empty
    EXPECT_STREQ(s.c_str(), "abcdef");
    s.cat("ghijklmnopqrst");    //exactly full
    EXPECT_STREQ(s.c_str(), "abcdefghijklmnopqrst");
    EXPECT_EQ(s.data(), buf);
}

TEST(dstring, cat_itself)
{
    dstring s;
    s.reserve(8);
    s.cat("abcd");
    s.cat(s);
    EXPECT_STREQ(s.c_str(), "abcdabcd");
}

TEST(dstring, append_frw_grows_x2)
{
    dstring s;
    s.append_frw("0123456789");    //inside the object
    EXPECT_EQ(s.capacity(), 15u);
    s.append_frw("abcdef");        //16 > 15: x2
    EXPECT_STREQ(s.c_str(), "0123456789abcdef");
    EXPECT_EQ(s.capacity(), 30u);
    s.append_frw(dstring{"g"});
    EXPECT_EQ(s.capacity(), 30u);  //fits, no growth
    const std::string big(50, 'z');
    s.append_frw(big.c_str());     //17 + 50 = 67 > 60 (x2): exactly what is needed
    EXPECT_EQ(s.length(), 67u);
    EXPECT_EQ(s.capacity(), 67u);
    EXPECT_STREQ(s.c_str() + 17, big.c_str());
}

TEST(dstring, append_frw_many)
{
    dstring s;
    std::string ref;
    for(int i = 0; i < 1000; ++i){
        std::string n = std::to_string(i);
        s.append_frw(n.c_str());
        ref += n;
    }
    EXPECT_EQ(s.length(), ref.size());
    EXPECT_STREQ(s.c_str(), ref.c_str());
}

TEST(dstring, append_frw_itself_when_growing)
{
    dstring s{"abc"};
    s.append_frw(s);           //the source is in the buffer being replaced
    EXPECT_STREQ(s.c_str(), "abcabc");
    s.append_frw(s.c_str() + 4);
    EXPECT_STREQ(s.c_str(), "abcabcbc");
}

TEST(dstring, append_bkw)
{
    dstring s;
    s.append_bkw("cd");
    s.append_bkw("ab");
    EXPECT_STREQ(s.c_str(), "abcd");
    s.reserve(16);
    s.cat("world");
    s.append_bkw(dstring{"hello "});   //fits: in place
    EXPECT_STREQ(s.c_str(), "hello world");
    EXPECT_EQ(s.capacity(), 16u);
}

TEST(dstring, append_bkw_itself_in_place)
{
    dstring s;
    s.reserve(16);
    s.cat("abcdef");
    s.append_bkw(s.c_str() + 4);   //"ef" moves with the content before being copied
    EXPECT_STREQ(s.c_str(), "efabcdef");
    s.append_bkw(s);               //exactly full: in place, the source is itself
    EXPECT_STREQ(s.c_str(), "efabcdefefabcdef");
}

TEST(dstring, expand_keeps_content)
{
    dstring s{"abc"};
    s.expand(10);
    EXPECT_EQ(s.capacity(), 25u);
    EXPECT_STREQ(s.c_str(), "abc");
    s.cat("0123456789");
    EXPECT_STREQ(s.c_str(), "abc0123456789");

    dstring e;
    e.expand(4);
    EXPECT_EQ(e.capacity(), 19u);
    EXPECT_STREQ(e.c_str(), "");
}

TEST(dstring, reserve_restarts)
{
    dstring s{"abc"};
    s.reserve(10);
    EXPECT_TRUE(s.empty());
    EXPECT_STREQ(s.c_str(), "");
}

TEST(dstring, remove_file_extension)
{
    EXPECT_STREQ(dstring::remove_file_extension(dstring{"model.obj"}).c_str(), "model");
    //strcspn used the extension as a set of characters: "terrain.tga" stopped at 'r'
    EXPECT_STREQ(dstring::remove_file_extension(dstring{"terrain.tga"}).c_str(), "terrain");
    EXPECT_STREQ(dstring::remove_file_extension(dstring{"a.tar.gz"}).c_str(), "a.tar");
    EXPECT_STREQ(dstring::remove_file_extension(dstring{"noext"}).c_str(), "noext");   //no extension
    EXPECT_STREQ(dstring::remove_file_extension(dstring{"dir.v2/file"}).c_str(), "dir.v2/file");
    EXPECT_STREQ(dstring::remove_file_extension(dstring{"dir.v2\\f.png"}).c_str(), "dir.v2\\f");
    EXPECT_STREQ(dstring::remove_file_extension(dstring{".hidden"}).c_str(), ".hidden");
    EXPECT_STREQ(dstring::remove_file_extension(dstring{"d/.hidden"}).c_str(), "d/.hidden");
    EXPECT_STREQ(dstring::remove_file_extension(dstring{}).c_str(), "");
    EXPECT_EQ(dstring::remove_file_extension(dstring{"x.y"}).length(), 1u);
}

TEST(dstring, to_string)
{
    EXPECT_STREQ(dstring::to_string(size_t(0)).c_str(), "0");
    EXPECT_STREQ(dstring::to_string(size_t(18446744073709551615ull)).c_str(), "18446744073709551615");
    EXPECT_STREQ(dstring::to_string(uint32_t(7)).c_str(), "7");
    auto neg = dstring::to_string(int32_t(-123));   //negative number
    EXPECT_STREQ(neg.c_str(), "-123");
    EXPECT_EQ(neg.length(), 4u);
    EXPECT_STREQ(dstring::to_string(int32_t(-2147483647 - 1)).c_str(), "-2147483648");
    EXPECT_STREQ(dstring::to_string(2.25f).c_str(), "2.250000");   //used a 1 MB stack buffer
    EXPECT_STREQ(dstring::to_string(1e30f).c_str(), "1000000015047466219876688855040.000000");
}

TEST(dstring_death, cat_beyond_capacity_aborts)
{
    EXPECT_DEATH({ dstring s; s.reserve(20); s.cat("0123456789abcdefghijk"); }, "");   //21
    EXPECT_DEATH({ dstring s; s.cat("0123456789abcdef"); }, "");                       //16 > 15
}

TEST(dstring_death, runtime_null_aborts)
{
    const char *volatile p = nullptr;
    EXPECT_DEATH({ dstring s{p}; (void)s; }, "");
    EXPECT_DEATH({ dstring s; s.append_frw(p); }, "");
}

TEST(dstring_death, reserve_zero_aborts)
{
    EXPECT_DEATH({ dstring s; s.reserve(0); }, "");
}



//=====================================================================================
//----THREADS: one shared string, protected by an external lock (the documented use)
//=====================================================================================
namespace {
    //two writers append fixed-size words, a reader checks the length is always whole words
    template <typename S, typename APPEND>
    void shared_appends(S &s, APPEND append, size_t words_per_thread){
        std::mutex m;
        auto writer = [&](const char *word){
            for(size_t i = 0; i < words_per_thread; ++i){
                std::lock_guard<std::mutex> lock{m};
                append(s, word);
            }
        };
        std::thread reader{[&]{
            for(int i = 0; i < 2000; ++i){
                std::lock_guard<std::mutex> lock{m};
                EXPECT_EQ(s.length() % 4, 0u);
                EXPECT_EQ(std::strlen(s.c_str()), s.length());
            }
        }};
        std::thread a{writer, "aaaa"}, b{writer, "bbbb"};
        a.join(); b.join(); reader.join();

        EXPECT_EQ(s.length(), 2 * 4 * words_per_thread);
        size_t na = 0, nb = 0;
        for(size_t i = 0; i < s.length(); i += 4){   //words never interleave
            if(std::strncmp(s.c_str() + i, "aaaa", 4) == 0) ++na;
            else if(std::strncmp(s.c_str() + i, "bbbb", 4) == 0) ++nb;
        }
        EXPECT_EQ(na, words_per_thread);
        EXPECT_EQ(nb, words_per_thread);
    }
}//{}

TEST(strings_threads, shared_dstring_with_external_lock)
{
    dstring s;
    shared_appends(s, [](dstring &d, const char *w){ d.append_frw(w); }, 2000);   //grows while shared
}

TEST(strings_threads, shared_xstring_with_external_lock)
{
    xstring<2 * 4 * 500 + 1> s;
    shared_appends(s, [](auto &x, const char *w){ x.append(w); }, 500);
}

//block containers (sub_array, sub_hstable) move elements with memcpy
static_assert(edera::is_trivially_relocatable<xstring<8>>::value,  "xstring is trivially relocatable");
