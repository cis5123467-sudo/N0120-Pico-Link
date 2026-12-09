#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

typedef struct { const char *text; size_t size; } MathSpan;
typedef struct { int width, above, below; } MathBox;
typedef void (*MathGlyph)(const char *, int, int, bool);
typedef void (*MathRule)(int, int, int);

static size_t math_group(MathSpan s) {
    if (!s.size || s.text[0]!='[') return 0;
    unsigned depth=1;
    for(size_t i=1;i<s.size;i++) {
        if(s.text[i]=='[') depth++;
        if(s.text[i]==']' && --depth==0) return i+1;
    }
    return 0;
}

static MathSpan math_slice(MathSpan s, size_t start, size_t size) {
    return (MathSpan){s.text+start,size};
}

static MathBox math_layout(MathSpan s, int x, int baseline, bool large,
                           MathGlyph glyph, MathRule rule, unsigned depth) {
    MathBox box={0,large?18:12,large?4:3};
    int step=large?10:7;
    while(s.size) {
        MathBox part={step,box.above,box.below};
        size_t used=1, left=depth<8?math_group(s):0, right=0;
        if(left && left+1<s.size && s.text[left]=='/')
            right=math_group(math_slice(s,left+1,s.size-left-1));
        if(right) {
            MathSpan a=math_slice(s,1,left-2), b=math_slice(s,left+2,right-2);
            MathBox top=math_layout(a,0,0,large,NULL,NULL,depth+1);
            MathBox bottom=math_layout(b,0,0,large,NULL,NULL,depth+1);
            part=(MathBox){(top.width>bottom.width?top.width:bottom.width)+6,
                top.above+top.below+3,bottom.above+bottom.below+3};
            if(glyph) {
                math_layout(a,x+(part.width-top.width)/2,baseline-top.below-3,large,glyph,rule,depth+1);
                math_layout(b,x+(part.width-bottom.width)/2,baseline+bottom.above+3,large,glyph,rule,depth+1);
                rule(x,baseline,part.width);
            }
            used=left+1+right;
        } else if(depth<8 && s.size>3 && !memcmp(s.text,"√",3) &&
                  (left=math_group(math_slice(s,3,s.size-3)))) {
            MathSpan inside=math_slice(s,4,left-2);
            MathBox inner=math_layout(inside,0,0,large,NULL,NULL,depth+1);
            part=(MathBox){step+inner.width+2,inner.above+2,inner.below};
            if(glyph) {
                glyph("√",x,baseline,large);
                math_layout(inside,x+step,baseline,large,glyph,rule,depth+1);
                rule(x+step,baseline-inner.above-1,inner.width+2);
            }
            used=3+left;
        } else if(depth<8 && s.size>1 && (s.text[0]=='^' || s.text[0]=='_')) {
            bool raised=s.text[0]=='^';
            left=math_group(math_slice(s,1,s.size-1));
            size_t n=left?left-2:1;
            if(!left && s.text[1]>='0' && s.text[1]<='9')
                while(n+1<s.size && s.text[n+1]>='0' && s.text[n+1]<='9') n++;
            while(!left && n+1<s.size && ((unsigned char)s.text[n+1]&0xc0)==0x80) n++;
            MathSpan index=math_slice(s,left?2:1,n);
            int offset=raised?-10:7;
            MathBox small=math_layout(index,x,baseline+offset,false,glyph,rule,depth+1);
            part=(MathBox){small.width,small.above-offset,small.below+offset};
            used=left?left+1:n+1;
        } else {
            while(used<s.size && ((unsigned char)s.text[used]&0xc0)==0x80) used++;
            if(glyph && used<=4) {
                char character[5]={0};
                memcpy(character,s.text,used);
                if(character[0]=='\n') character[0]=' ';
                glyph(character,x,baseline,large);
            }
        }
        x+=part.width;
        box.width+=part.width;
        if(part.above>box.above) box.above=part.above;
        if(part.below>box.below) box.below=part.below;
        s=math_slice(s,used,s.size-used);
    }
    return box;
}
