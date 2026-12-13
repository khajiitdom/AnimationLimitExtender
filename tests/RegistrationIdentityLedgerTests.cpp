#include "RegistrationIdentityLedger.h"
#include <iostream>
int main(){
    using ale::RegistrationIdentityLedger;
    RegistrationIdentityLedger a{1,"DefaultFemale","Actors\\Character",
        {"a.hkx","b.hkx","a.hkx"},{"a.hkx","b.hkx","a.hkx","c.hkx"}};
    if(a.appendedCount()!=1||!a.resolveNative(1,2)||*a.resolveNative(1,2)!="a.hkx"||
       a.resolveNative(2,2)||a.resolveNative(1,65536))return 1;
    auto b=a;b.after[1]="other.hkx";if(b.appendOnly()||b.appendedCount())return 2;
    b=a;b.after.pop_back();if(b.appendedCount()!=0)return 3;
    b=a;b.after.pop_back();b.after.pop_back();if(b.appendOnly())return 4;
    b=a;b.after.back().clear();if(b.appendOnly())return 5;
    b=a;b.generation=2;b.project="DefaultMale";
    if(!b.appendOnly()||b.resolveNative(1,0))return 6;
    std::cout<<"Registration identity ledger: ordered before/after, aliases and scoped generations verified\n";
}
