/* One-time extraction of the ISO 11172-3 synthesis window D[0..511] by probing the float
 * synthesis filterbank of minimp3 (CC0) with impulses; see tools/extract_window.py. */
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_FLOAT_OUTPUT
#define MINIMP3_NO_SIMD
#include "minimp3.h"
#include <stdio.h>
#include <string.h>
int main(void){
  static float grbuf[576], qmf[15*2*32], lins[(18+15)*64]; static float pcm[576];
  for(int k=0;k<32;k++){
    memset(qmf,0,sizeof qmf); memset(grbuf,0,sizeof grbuf);
    grbuf[18*k+0]=1.0f;
    mp3d_synth_granule(qmf, grbuf, 18, 1, pcm, lins);
    for(int n=0;n<576;n++) printf("%.9g ", pcm[n]); printf("\n");
  }
}
