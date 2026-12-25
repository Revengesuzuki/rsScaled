// compare geometry <a> <b>   how closely two dumps agree
// compare uia <a> <b>        the same for what UI Automation reports
// compare look <dump> <names>  numbers and picture of the named controls, separated by commas
// compare findings <base> <scaled>   layout problems that the scaled run has and the base run does not
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>
struct W{unsigned h,p,o;int id;std::string cls,txt;unsigned long st;int vis;int r[4],cw,ch,nw,nh,ww,wh,ideal,font;};
struct T{unsigned h;int nw,nh,hw,hh;unsigned f;std::string t;};
struct D{std::vector<T>drawn;std::vector<W>w;std::map<unsigned,int>by;int work[4]{};int aware=-1,dpi=0;};
static std::string low(std::string s){for(auto&c:s)c=(char)tolower(c);return s;}
static D load(const char*p){D d;std::ifstream f(p);std::string l;while(std::getline(f,l)){std::vector<std::string>t;std::stringstream s(l);std::string x;while(std::getline(s,x,'\t'))t.push_back(x);
  if(t.size()>=5&&t[0]=="work"){for(int i=0;i<4;i++)d.work[i]=atoi(t[i+1].c_str());continue;} if(t.size()>=3&&t[0]=="aware"){d.aware=atoi(t[1].c_str());d.dpi=atoi(t[2].c_str());continue;} if(t.size()>=8&&t[0]=="drawn"){auto z=[&](int i){return atoi(t[i].c_str());};d.drawn.push_back({(unsigned)strtoul(t[1].c_str(),0,10),z(2),z(3),z(4),z(5),(unsigned)strtoul(t[6].c_str(),0,10),t[7]});continue;}
  if(t.size()<20)continue;
  auto n=[&](int i){return atoi(t[i].c_str());};W w{(unsigned)strtoul(t[0].c_str(),0,10),(unsigned)strtoul(t[1].c_str(),0,10),(unsigned)strtoul(t[2].c_str(),0,10),n(3),low(t[4]),t[5]=="-"?"":t[5],strtoul(t[6].c_str(),0,10),n(7),{n(8),n(9),n(10),n(11)},n(12),n(13),n(14),n(15),n(16),n(17),n(18),n(19)};
  d.by[w.h]=(int)d.w.size();d.w.push_back(w);}return d;}
static const W*par(const D&d,const W&w){auto i=d.by.find(w.p);return i==d.by.end()?nullptr:&d.w[i->second];}
static bool shown(const D&d,const W&w){for(const W*x=&w;x;x=par(d,*x))if(!x->vis)return false;return w.r[2]>w.r[0]&&w.r[3]>w.r[1];}
static std::map<unsigned,std::string> keys(const D&d){std::map<unsigned,std::string>k;std::map<std::string,int>n;for(auto&w:d.w){auto*p=par(d,w);std::string b=(p?k[p->h]:std::string())+"/"+(w.cls.find(':')==0||w.cls.rfind("afx",0)==0?"afx":w.cls)+"#"+std::to_string(w.id>0&&w.id<65536&&w.cls.rfind("windowsforms",0)?w.id:0);k[w.h]=b+"."+std::to_string(n[b]++);}return k;}
struct F{std::string kind,key;const W*w;std::string why;};
static bool in(const std::string&s,std::initializer_list<const char*>l){for(auto*x:l)if(s==x)return true;return false;}
static std::vector<F> rules(const D&d){auto k=keys(d);std::vector<F>f;char b[256];
  for(auto&w:d.w){if(!shown(d,w))continue;auto*p=par(d,w);bool st=w.cls=="static"||w.cls.find(".static.")!=std::string::npos;
    // A see-through control repaints its parent's text behind itself; that text is the parent's.
    auto parents=[&](const std::string&t){for(auto*q=p;q;q=par(d,*q))for(auto&y:d.drawn)if(y.h==q->h&&y.t==t)return true;return false;};
    for(auto&x:d.drawn)if(x.h==w.h&&x.hw>0&&x.hh>0&&(x.t==w.txt||!parents(x.t))){bool soft=x.f&0x4C000;int line=x.nh;if(x.nw>x.hw+1||x.nh>x.hh+std::max(1,line/8)){snprintf(b,sizeof b,"\"%.40s\" needs %dx%d, has %dx%d",x.t.c_str(),x.nw,x.nh,x.hw,x.hh);f.push_back({soft?"shortened":"clipped",k[w.h]+x.t.substr(0,40),&w,b});}}
    if(p&&w.cls!="tooltips_class32"&&!(st&&w.txt.empty())&&!(p->st&0x300000)&&!in(p->cls,{"combobox","comboboxex32","rebarwindow32","toolbarwindow32","syspager","mdiclient","syslistview32"})){int o=std::max({p->r[0]-w.r[0],p->r[1]-w.r[1],w.r[2]-p->r[2],w.r[3]-p->r[3]});if(o>2){snprintf(b,sizeof b,"%dpx outside its parent",o);f.push_back({"outside",k[w.h],&w,b});}}
    if(!p&&!(w.st&0x01000000)){int o=std::max(w.r[2]-d.work[2],w.r[3]-d.work[3]);if(o>8){snprintf(b,sizeof b,"window %dx%d runs %dpx past the %dx%d work area",w.r[2]-w.r[0],w.r[3]-w.r[1],o,d.work[2],d.work[3]);f.push_back({"offscreen",k[w.h],&w,b});}}}
  return f;}
struct U{int type,off,r[4];std::string name;};
static std::map<std::string,U> loadUia(const char*p){std::map<std::string,U>m;std::ifstream f(p);std::string l;while(std::getline(f,l)){std::stringstream s(l);std::string k,n;U u{};std::getline(s,k,'\t');s>>u.type>>u.off>>u.r[0]>>u.r[1]>>u.r[2]>>u.r[3];s.ignore();std::getline(s,u.name);m[k]=u;}return m;}
static int uia(const char*a,const char*b){auto x=loadUia(a),y=loadUia(b);int n=0,same=0,big=0,grew=0;std::vector<std::string>ex;for(auto&[k,u]:x){auto i=y.find(k);if(i==y.end()||i->second.type!=u.type)continue;auto&w=i->second;int uw=u.r[2]-u.r[0],uh=u.r[3]-u.r[1],ww=w.r[2]-w.r[0],wh=w.r[3]-w.r[1];if(uw<1||ww<1)continue;++n;int e=std::max(abs(uw-ww),abs(uh-wh));same+=e<=2;big=std::max(big,e);grew+=wh>uh;if(e>2&&ex.size()<6){char s[200];snprintf(s,sizeof s,"    type %d \"%.30s\" %dx%d vs %dx%d\n",u.type,u.name.c_str(),uw,uh,ww,wh);ex.push_back(s);}}
  printf("  %zu vs %zu elements, size within 2px: %d/%d (max %d), taller in the second: %d\n",x.size(),y.size(),same,n,big,grew);for(auto&s:ex)printf("%s",s.c_str());if(x.size()<12)for(auto&[k,u]:x)printf("    %s\n",u.name.c_str());return 0;}
// Prints a control as characters: enough to see whether its text is whole.
static void show(const char*tsv,const W&w){std::ifstream f(std::string(tsv)+".bmp",std::ios::binary);std::string d((std::istreambuf_iterator<char>(f)),{});if(d.size()<54)return;int W0=*(int*)&d[18],H0=-*(int*)&d[22];auto lum=[&](int x,int y){auto*p=(unsigned char*)&d[54+(size_t)(y*W0+x)*4];return p[0]*11+p[1]*59+p[2]*30;};
  int x0=std::max(0,w.r[0]),x1=std::min({W0,w.r[2]+6,x0+150}),y0=std::max(0,w.r[1]),y1=std::min({H0,w.r[3],y0+40});if(x1<=x0||y1<=y0)return;int bg=lum(x0,y0);printf("      %s\n",tsv);for(int y=y0;y<y1;y++){std::string l;for(int x=x0;x<x1;x++)l+=x==w.r[2]?'|':abs(lum(x,y)-bg)>5000?'#':abs(lum(x,y)-bg)>2500?'+':' ';printf("      %s\n",l.c_str());}}
int main(int c,char**v){if(c<4)return 2;if(std::string(v[1])=="uia")return uia(v[2],v[3]);
  if(std::string(v[1])=="look"){D d=load(v[2]);std::stringstream s(v[3]);std::string n;while(std::getline(s,n,','))for(auto&w:d.w)if(w.txt==n&&shown(d,w)){printf("  \"%s\" style %lx: window %dx%d\n",n.c_str(),w.st&0xffff,w.cw,w.ch);for(auto&x:d.drawn)if(x.h==w.h)printf("    drawn \"%s\" needs %dx%d, has %dx%d, flags %x\n",x.t.c_str(),x.nw,x.nh,x.hw,x.hh,x.f);show(v[2],w);}return 0;}D a=load(v[2]),b=load(v[3]);auto ka=keys(a),kb=keys(b);if(a.w.empty()||b.w.empty()){printf("  no data (%zu, %zu windows)\n",a.w.size(),b.w.size());return 2;}
  if(std::string(v[1])=="geometry"){std::map<std::string,const W*>m;for(auto&w:b.w)m[kb[w.h]]=&w;int n=0,same=0,big=0,nt=0,ts=0,tb=0;std::vector<std::string>ex;
    for(auto&w:a.w){auto i=m.find(ka[w.h]);if(i==m.end()||!shown(a,w)||!shown(b,*i->second))continue;auto&x=*i->second;++n;int e=std::max(abs((w.r[2]-w.r[0])-(x.r[2]-x.r[0])),abs((w.r[3]-w.r[1])-(x.r[3]-x.r[1])));same+=e<=2;big=std::max(big,e);if(e>2&&ex.size()<4){char s[200];snprintf(s,sizeof s,"    %s#%d \"%.24s\" %dx%d vs %dx%d\n",w.cls.c_str(),w.id,w.txt.c_str(),w.r[2]-w.r[0],w.r[3]-w.r[1],x.r[2]-x.r[0],x.r[3]-x.r[1]);ex.push_back(s);}
      if(w.txt==x.txt&&!w.txt.empty()&&w.nw>=0){++nt;int q=std::max(abs(w.nw-x.nw),abs(w.nh-x.nh));ts+=q<=2;tb=std::max(tb,q);}}
    printf("  size within 2px: %d/%d (max %d), text need within 2px: %d/%d (max %d), aware %d/%d dpi %d/%d\n",same,n,big,ts,nt,tb,a.aware,b.aware,a.dpi,b.dpi);for(auto&s:ex)printf("%s",s.c_str());return 0;}
  auto fa=rules(a),fb=rules(b);std::set<std::string>old;for(auto&x:fa)old.insert(x.kind+x.key);int nw=0,vis=0,nofont=0;for(auto&w:b.w)if(shown(b,w)){vis++;nofont+=(w.cls=="button"||w.cls=="static")&&!w.txt.empty()&&!w.font;}for(auto&x:fb)nw+=x.kind!="shortened"&&!old.count(x.kind+x.key);
  printf("  %d visible, %zu findings at base, %zu scaled, %d new; %d labels without a font of their own\n",vis,fa.size(),fb.size(),nw,nofont);int sh=0;for(auto&x:fb)if(!old.count(x.kind+x.key)&&sh++<16)printf("    %s %s#%d \"%.40s\": %s\n",x.kind.c_str(),x.w->cls.c_str(),x.w->id,x.w->txt.c_str(),x.why.c_str());
  for(auto&x:fb)if(old.count(x.kind+x.key)&&x.kind=="clipped")printf("    also at base: %s \"%.40s\": %s\n",x.w->cls.c_str(),x.w->txt.c_str(),x.why.c_str());
  int pic=0;for(auto&x:fb)if(!old.count(x.kind+x.key)&&x.kind=="clipped"&&pic++<3){for(auto&w:a.w)if(ka[w.h]==x.key)show(v[2],w);show(v[3],*x.w);}
  return nw?1:0;}
