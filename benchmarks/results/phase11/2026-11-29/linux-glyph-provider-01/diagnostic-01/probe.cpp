#include <pango/pangoft2.h>
#include <algorithm>
#include <cstdio>
#include <vector>
#include <cstdint>
int main(){
 auto* map=pango_ft2_font_map_new();pango_ft2_font_map_set_resolution(PANGO_FT2_FONT_MAP(map),96,96);
 auto* ctx=pango_font_map_create_context(map);pango_context_set_round_glyph_positions(ctx,TRUE);auto* lay=pango_layout_new(ctx);
 auto* desc=pango_font_description_from_string("DejaVu Sans");pango_font_description_set_absolute_size(desc,23*PANGO_SCALE);pango_layout_set_font_description(lay,desc);pango_layout_set_width(lay,-1);pango_layout_set_text(lay,"Hello 한글",-1);
 const int W=320,H=96; std::vector<unsigned char> full(W*H), assembled(W*H); FT_Bitmap bm{}; bm.rows=H;bm.width=W;bm.pitch=W;bm.buffer=full.data();bm.num_grays=256;bm.pixel_mode=FT_PIXEL_MODE_GRAY;pango_ft2_render_layout_subpixel(&bm,lay,4*PANGO_SCALE,4*PANGO_SCALE);
 auto* iter=pango_layout_get_iter(lay); do {auto* run=pango_layout_iter_get_run_readonly(iter); if(!run)continue;auto* font=run->item->analysis.font;auto* fn=pango_font_describe(font);PangoRectangle logical{};pango_layout_iter_get_run_extents(iter,nullptr,&logical);auto baseline=pango_layout_iter_get_run_baseline(iter);printf("RUN family=%s x=%d baseline=%d\n",pango_font_description_get_family(fn),logical.x,baseline);int pen=logical.x;
 for(int i=0;i<run->glyphs->num_glyphs;++i){auto info=run->glyphs->glyphs[i];PangoRectangle ink{};pango_font_get_glyph_extents(font,info.glyph,&ink,nullptr);pango_extents_to_pixels(&ink,nullptr);int x=PANGO_PIXELS(4*PANGO_SCALE+pen+info.geometry.x_offset),y=PANGO_PIXELS(4*PANGO_SCALE+baseline+info.geometry.y_offset);pen+=info.geometry.width; if(ink.width<=0||ink.height<=0)continue;
 const int pad=4,w=ink.width+2*pad,h=ink.height+2*pad;std::vector<unsigned char> data(w*h);FT_Bitmap single{};single.rows=h;single.width=w;single.pitch=w;single.buffer=data.data();single.num_grays=256;single.pixel_mode=FT_PIXEL_MODE_GRAY;auto* g=pango_glyph_string_new();pango_glyph_string_set_size(g,1);g->glyphs[0]={};g->glyphs[0].glyph=info.glyph;g->log_clusters[0]=0;pango_ft2_render(&single,font,g,-ink.x+pad,-ink.y+pad);pango_glyph_string_free(g);
 int minx=w,miny=h,maxx=-1,maxy=-1;for(int yy=0;yy<h;++yy)for(int xx=0;xx<w;++xx)if(data[yy*w+xx]){minx=std::min(minx,xx);maxx=std::max(maxx,xx);miny=std::min(miny,yy);maxy=std::max(maxy,yy);int dx=x+ink.x-pad+xx,dy=y+ink.y-pad+yy;if(dx>=0&&dx<W&&dy>=0&&dy<H)assembled[dy*W+dx]=std::max(assembled[dy*W+dx],data[yy*w+xx]);}
 printf("glyph=%u origin=(%d,%d) metrics=(%d,%d %dx%d) actual relative=(%d,%d)-(%d,%d) offset=(%d,%d)\n",info.glyph,x,y,ink.x,ink.y,ink.width,ink.height,ink.x-pad+minx,ink.y-pad+miny,ink.x-pad+maxx,ink.y-pad+maxy,info.geometry.x_offset,info.geometry.y_offset);
 } pango_font_description_free(fn);
 }while(pango_layout_iter_next_run(iter));int diffs=0; for(int i=0;i<W*H;++i)if(full[i]!=assembled[i]){if(diffs<20)printf("diff %d,%d expected=%d assembled=%d\n",i%W,i/W,full[i],assembled[i]);++diffs;}printf("padded assembled diffs=%d test pixel 74,11 expected=%d assembled=%d\n",diffs,full[11*W+74],assembled[11*W+74]);pango_layout_iter_free(iter);pango_font_description_free(desc);g_object_unref(lay);g_object_unref(ctx);g_object_unref(map);}