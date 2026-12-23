#pragma once
// GPU renderer. The graphics chip code records what the game draws in each field; this side replays such a recording on the graphics card at
// any resolution, and at any moment between two fields by moving every vertex along the line between its old and its new place.
#include "common.h"
#include <memory>
#include <vector>
struct GVtx{ float x,y; float z; float q; float s,t; u32 rgba; };                       // x,y in PS2 pixels; z as a fraction of 2^32
struct GTex{ u64 uid=0; int w=0,h=0,levels=1; const u32* px[7]={}; std::shared_ptr<const void> hold[7]; };   // decoded texels, kept alive by the recording
enum GOp : u8 { G_DRAW, G_CLEARZ, G_COPY, G_UPLOAD };
struct GState{                                                                       // everything that forces a separate draw call. Compared with memcmp, so no gaps.
  u8 op=G_DRAW,abe=0,A=0,B=0,C=0,D=0,fix=0,mask=15; u8 zwrite=0,zge=0,atst=1,aref=0,fba=0,tme=0,tfx=0,tcc=0; u8 fst=0,lin=0,wms=0,wmt=0,yhalf=0,mips=0,lodl=0,lcm=0;
  s16 target=-1,src=-1; s16 tw=0,th=0,minu=0,maxu=0,minv=0,maxv=0,sx0=0,sx1=0,sy0=0,sy1=0; s32 tex=-1,lodk=0; float clearz=0; u32 texid=0; };
struct GDraw{ GState s; u32 ifirst=0,icount=0; s16 rx=0,ry=0,rw=0,rh=0,dx=0,dy=0; u32 data=0; };   // rectangle of copies and uploads
// id: fingerprint of the model data, id2: of its texture layout only (stays when the model bends); obj: which object it belongs to (its matrix, as a hash)
struct GStrip{ u32 id=0,id2=0,obj=0; }; extern GStrip gs_strip_info;
struct GChunk{ u32 v0,n; u32 draw; u32 id,id2,obj; u8 kind; };                                          // one strip or sprite as the game sent it: the unit that is followed from field to field
struct GRec{ u64 field=0; int shown=0; int parity=0; float wide=1; std::vector<GDraw> draws; std::vector<GVtx> v; std::vector<u32> idx; std::vector<GChunk> chunks; std::vector<GTex> tex; std::vector<u32> data; double due=0; void clear(){ draws.clear(); v.clear(); idx.clear(); chunks.clear(); tex.clear(); data.clear(); } };
typedef std::shared_ptr<GRec> GRecP;
// ---- recorder (gs.cpp)
void gs_gpu(bool on); bool gs_gpu_on(); GRecP gs_take_record();                          // switch at a field boundary; take what was drawn since the last call
extern u8 gs_mem[]; u32 gs_mem_read32(u32 page,int x,int y); void gs_mem_write32(u32 page,int x,int y,u32 v);
extern float view_wide;                                                              // horizontal squeeze of the 3D view: 1 as original, 0.75 on a 16:9 window. The window stretches it back, so more of the scene is visible.
// ---- renderer (gfx.cpp), used by one thread at a time
struct GQuality{ int sx=1,sy=1,msaa=1; bool original=true; int filter=0; bool smooth=false; bool operator==(const GQuality& o) const { return sx==o.sx&&sy==o.sy&&msaa==o.msaa&&original==o.original&&filter==o.filter&&smooth==o.smooth; } };
struct GMotion{ bool valid=false,cut=false,gap=false,blank=false;                                          // gap: widescreen, but the scenery ends before the sides of the picture; blank: next to nothing is drawn
  int matched=0,moved=0,snapped=0,total=0,welded=0; float median=0,residual=0; };
struct ID3D11Device; struct ID3D11DeviceContext; struct ID3D11ShaderResourceView;
struct Gfx; void gfx_prepare(); Gfx* gfx_new(ID3D11Device*,ID3D11DeviceContext*); void gfx_free(Gfx*);
struct GPair; typedef std::shared_ptr<GPair> GPairP; GPairP gfx_pair(GRecP prev,GRecP cur,bool original,bool still);     // match two fields ahead of time, on any thread. still: no in-between pictures wanted
void gfx_quality(Gfx*,const GQuality&); void gfx_frame(Gfx*,GRecP,GPairP ready=nullptr);                      // make `rec` the current frame; the one before becomes its starting point
void gfx_render(Gfx*,float alpha);                                                     // 0 = previous frame, 1 = current frame
ID3D11ShaderResourceView* gfx_image(Gfx*,int& w,int& h,int& parity,bool previous=false); const GMotion& gfx_motion(Gfx*);
bool gfx_read(Gfx*,std::vector<u32>& px,int& w,int& h); void gfx_download(Gfx*);         // picture to memory; all buffers back to PS2 memory
void gfx_wait(Gfx*);                                                                    // wait until the card has done everything (tests without a window)
double gfx_gpu_ms(Gfx*,float alpha,u64& pixels);                                       // measures drawing the current frame (waits for the graphics card)
struct GfxCost{ double match_ms=0,submit_ms=0,pair_ms=0; int draws=0,verts=0; }; extern GfxCost gfx_cost;
