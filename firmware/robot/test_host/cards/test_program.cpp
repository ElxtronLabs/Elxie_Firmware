#include <stdio.h>
#include <assert.h>
#include "card_program.h"
#include "card_reader.h"
#include "vm/program.h"
static bool yes(uint8_t){return true;}
int main(){
  // 1. card code <-> cells: matches the printed cards (Happy = 11 reads W W B W B B top..bottom = P b4 b3 b2 b1 b0? )
  for(int c=0;c<32;c++){bool ok; uint8_t cells=cards::codeToCells(c); assert(cards::cellsToCode(cells,&ok)==c && ok);
    // any single-cell error is caught
    for(int b=0;b<6;b++){bool ok2; cards::cellsToCode(cells^(1<<b),&ok2); assert(!ok2);} }
  bool ok; cards::cellsToCode(0,&ok); assert(!ok); cards::cellsToCode(0x3F,&ok); assert(!ok);
  uint8_t h=cards::codeToCells(11); printf("Happy cells P..b0: ");
  for(int b=5;b>=0;b--) {printf("%c",(h>>b)&1?87:66);}
  printf("\n");
  // 2. programs
  uint8_t img[4096];
  uint8_t all[9]={3,4,5,6,7,8,9,10,11};
  size_t n=cardprog::build(all,9,img,sizeof img);
  elx::Program p; auto e=elx::parseProgram(img,n,p,yes,yes); printf("all cards: %zu bytes, load %d\n",n,(int)e); assert(e==elx::LoadError::OK);
  FILE*f=fopen("all.elxb","wb");fwrite(img,1,n,f);fclose(f);
  uint8_t big[20]; for(int i=0;i<20;i++) big[i]=3+(i*7)%9;
  n=cardprog::build(big,20,img,sizeof img); e=elx::parseProgram(img,n,p,yes,yes); printf("20 steps: %zu bytes, load %d\n",n,(int)e); assert(e==elx::LoadError::OK);
  f=fopen("twenty.elxb","wb");fwrite(img,1,n,f);fclose(f);
  uint8_t bad[1]={2}; assert(cardprog::build(bad,1,img,sizeof img)==0);
  assert(cardprog::build(all,0,img,sizeof img)==0);
  puts("OK");
}
