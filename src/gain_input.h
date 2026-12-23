#pragma once
#include <algorithm>
#include <string_view>
// The engine's existing gain range is 0-150%. Invalid/empty input preserves the previous value.
inline int parsedGain(std::wstring_view text,int previous){
    if(text.empty()||text.size()>3)return previous;
    int n=0;
    for(wchar_t c:text){if(c<L'0'||c>L'9')return previous;n=n*10+(c-L'0');}
    return std::clamp(n,0,150);
}

// Bidirectional mapping uses the exact same visible rail endpoints for pointer and drawing.
inline int gainAtPixel(int x,int left,int right){
    if(right<=left)return 0;
    const long long span=static_cast<long long>(right)-left;
    const long long offset=static_cast<long long>(std::clamp(x,left,right))-left;
    return static_cast<int>((offset*150+span/2)/span);
}
inline int gainPixel(int gain,int left,int right){
    if(right<=left)return left;
    const long long span=static_cast<long long>(right)-left;
    return left+static_cast<int>((span*std::clamp(gain,0,150)+75)/150);
}
