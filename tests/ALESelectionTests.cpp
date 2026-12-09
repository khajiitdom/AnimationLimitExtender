#include "ALESelection.h"
int main(){
    using namespace ale_source;
    std::vector<SelectionItem> items{{true,0,10},{false,1,10},{true,2,20},{false,3,5}};
    std::vector<std::size_t> calls;
    auto a=choose(items,[&](auto x){calls.push_back(x.index);return x.index!=2;});
    if(!a||a->extended||a->index!=1||calls!=std::vector<std::size_t>{2,1})return 1;
    auto b=choose(items,[](auto){return true;});
    if(!b||!b->extended||b->index!=2)return 2;
    if(choose(items,[](auto){return false;}))return 3;
    std::vector<SelectionItem> native{{false,1,10},{false,0,10}};
    auto c=choose(native,[](auto){return true;});
    if(!c||c->index!=1)return 4;
    return 0;
}
