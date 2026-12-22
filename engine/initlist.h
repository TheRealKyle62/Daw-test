// Lets range-for loops over {a, b, c} compile without the standard library.
#pragma once
namespace std { template<class E> class initializer_list{const E*b;unsigned long n;constexpr initializer_list(const E*p,unsigned long s):b(p),n(s){}public:constexpr initializer_list():b(0),n(0){}constexpr const E*begin()const{return b;}constexpr const E*end()const{return b+n;}constexpr unsigned long size()const{return n;}}; }
