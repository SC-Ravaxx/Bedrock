// The constants of the engine's e^x, shared by the plain kernel table and the AVX2 one (NetKernels.cpp,
// NetKernelsAvx2.cpp; the table for AVX alone takes the plain one's e^x), which do the same operations in the same
// order and so give the same bits: no C library's exp is asked, whose last bit differs between systems. Constants
// only - no code - so the AVX2 file can take it.
//
// e^x = 2^n * e^r with n = x / ln 2 rounded and r = x - n * ln 2, |r| <= ln 2 / 2. ln 2 is taken in two parts: the
// high part has 17 bits, so n times it is exact for every n here. e^r is the polynomial of degree 6 through seven
// Chebyshev points of [-ln 2 / 2, ln 2 / 2], its coefficients worked out in 60-digit decimals and rounded to float:
// evaluated in float by Horner's rule its largest relative error against e^r is 9.8e-8 (200,001 points). The
// self-test's check of e^x states the error of the whole function.
#pragma once

namespace SCMiner {
namespace net {

// Outside this range x is taken as its nearest end: e^-87 = 1.6e-38 and e^87 = 6.1e37 are ordinary floats, so no
// result is denormal or infinite (a softmax's or a sigmoid's e^x that far out changes no digit of their answer)
constexpr float EXP_LOWEST = -87.0f, EXP_HIGHEST = 87.0f;
constexpr float EXP_LOG2E = 1.4426950216293335f;
constexpr float EXP_LN2_HI = 0.693145751953125f;      // 0x1.62e4p-1
constexpr float EXP_LN2_LO = 1.428606765330187e-06f;  // ln 2 - EXP_LN2_HI
constexpr float EXP_C0 = 1.0f, EXP_C1 = 1.0f, EXP_C2 = 0.5f;
constexpr float EXP_C3 = 0.16666415333747864f;
constexpr float EXP_C4 = 0.04166635125875473f;
constexpr float EXP_C5 = 0.00837512593716383f;
constexpr float EXP_C6 = 0.0013941108481958508f;

}  // namespace net
}  // namespace SCMiner
