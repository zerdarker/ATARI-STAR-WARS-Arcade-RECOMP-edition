/* No TIE may take its own strokes for one another when it turns: relief_tie_test DUMP (RELIEF_DUMP=file sw_win.exe) */
#include <algorithm>
#include <vector>
#include <stdint.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "../relief_pair.h"
struct pic { int ph; std::vector<relief_stroke> s; };
int main(int c, char **v) { std::vector<pic> A; char l[200]; FILE *f = fopen(v[1], "r");
 while (fgets(l, 200, f)) { if (*l == 'P') { double t; int p; sscanf(l, "P %lf %d", &t, &p); A.push_back({p,{}}); continue; }
  relief_stroke r{}; int j; unsigned g; sscanf(l, "%f %f %f %f %u %d %d", &r.x0,&r.y0,&r.x1,&r.y1,&g,&r.z,&j); r.rgb=g|0xFF000000u; r.join=j; A.back().s.push_back(r); }
 int ties=0, mixed=0, strokes=0, block=0; std::vector<int> fr, ta, tb;
 for (size_t i=1;i<A.size();i++) { if (A[i].ph!=0x20||A[i-1].ph!=0x20) continue; const auto&a=A[i-1].s,&b=A[i].s; relief_link(a,b,fr); relief_ties(a,ta); relief_ties(b,tb);
  if (ta.size()!=tb.size()) continue;
  for (size_t j=0;j<tb.size();j++) { int w=0,bl=0; for(int k=0;k<94;k++){ int q=fr[tb[j]+k]; if(q<0) bl++; else if(q!=ta[j]+k) w++; } ties++; mixed+=w>0; strokes+=w; block+=bl>0; } }
 printf("%d TIE, %d with swapped strokes (%d strokes), %d with missing links\n", ties, mixed, strokes, block); return mixed || block; }
