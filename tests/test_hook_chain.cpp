#include <cassert>
#include <iostream>
#include "../src/hook_chain.h"
int main() {
    int nativeReset, nativePresent, oursReset, oursPresent, otherReset, otherPresent;
    int *reset=&nativeReset,*present=&nativePresent,*previousReset=nullptr,*previousPresent=nullptr;
    bool resetInstalled=false,presentInstalled=false;
    auto resetCAS=[&](int* expected,int* hook) { assert(previousReset==expected);if(reset!=expected)return false;reset=hook;return true; };
    assert(chain_once(reset,&oursReset,previousReset,resetInstalled,resetCAS));
    // A second overlay races Present and then wraps our successful Reset hook.
    assert(!chain_once(present,&oursPresent,previousPresent,presentInstalled,[&](int*,int*){present=&otherPresent;return false;}));
    int* otherResetPrevious=reset;reset=&otherReset;
    assert(chain_once(reset,&oursReset,previousReset,resetInstalled,resetCAS));
    assert(previousReset==&nativeReset && otherResetPrevious==&oursReset && reset==&otherReset);
    assert(chain_once(present,&oursPresent,previousPresent,presentInstalled,[&](int* expected,int* hook){assert(previousPresent==expected);if(present!=expected)return false;present=hook;return true;}));
    assert(previousPresent==&otherPresent && present==&oursPresent);
    // Refuse to create a self-chain when installation state is unknown.
    bool unknown=false;int* previous=&nativeReset;
    assert(!chain_once(&oursReset,&oursReset,previous,unknown,resetCAS));
    assert(previous==&nativeReset && !unknown);
    std::cout<<"hook chain retry: ok\n";
}
