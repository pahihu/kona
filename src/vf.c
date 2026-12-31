#include "incs.h"
#include "k.h"
#include "km.h"
#include "ko.h"
#include "ks.h"
#include "vf.h"
#include "vg.h"
#ifdef KONA_GUI
#include "gui.h"
#endif

/* format */

Z I TNI(I p,C h);
Z I parseNI(S s,I n);

S CSK(K x){ R !x?0:4==xt?*kS(x):3==ABS(xt)?kC(x):0;}//non-allocating CSTRING from K. assumes +4,+-3 types are null-terminated

Z K formKsCS(S s)
{
  //Could remove this function. It's equivalent to Ks(sp(s))
  I n;while(isspace(*s))s++;
  if((n=strlen(s))){
    while(n&&isspace(s[n-1]))n--;
  }
  // S t=spn(s,n);
  S t=spI(s,n);
  if(!t)R 0; //oom
  K z=Ks(t);
  if(!z)R 0;
  R z;
}

K formKiCS(S s) //  0 $ "123\000456\000" is 123 ('\0' char)
{
  C *p,q=0;
  I r=IN;

  I w=parseNI(s,strlen(s));
  if(w) r=NI[w];
  else if(*s)
  {
    r=strtoll(s,&p,10);
    errno=0; //is this ok to do?
    q=*p;
    if(IN==r)r=-II;//if r < -0I then r=-0I
  }
  P(q && !isblank(q),DOE)
  R Ki(r);//oom
}

K formKfCS(S s) // 0.0 $ "123\000456\000" is 123 ('\0' char)
{
  C *p,q=0;
  F r=FN;

  I w=parseNI(s,strlen(s));
  if(w) r=ni[w];
  else if(*s)
  {
    r=strtod(s,&p);
    errno=0;//is this ok to do?
    q=*p;
    if(isnan(r))r=-FI; //'r==FN' does not work
  }
  P(q && !isblank(q),DOE)
  R Kf(r); //oom
}

Z K formatFn(K a){ V *v=kW(a),p; I i,k,n,r=0; K z=0; C t[256]=""; S s=(C*)t;
  SW(a->n){
    CS(1,for(i=0;(p=v[i]);i++){ L q=(L)p;
           if(q<DT_SIZE && q>=DT_SPECIAL_VERB_OFFSET){S u=DT[q].text; n=strlen(u); strncpy(s+r,u,n); r+=n;}
           else if((k=adverbClass(p))){t[r]=adverbsChar(p); if(k!=1)t[r+1]=':'; r++;}
           else if((k=sva(p))){t[r]=verbsChar(p); if(k!=2)t[r+1]=':'; r++;}
           else;}
         n=strlen(s); z=newK(-3,n); memcpy(kC(z),s,n+1);)
    CS(2,)
    CS(3,{S f=kC(kV(a)[CODE]); I n=strlen(f); z=newK(-3,n+2);
          kC(z)[0]='{';memcpy(kC(z)+1,f,n); kC(z)[n+1]='}'; kC(z)[n+2]=0;})}
  R z;}

Z K formatS(S x)
{ I n=strlen(x);
  K z=newK(-3,n);
  if(z)memcpy(kC(z),x,n); //OK since 3/-3 is null-terminated
  R z;
}
Z K formatF(F x, I y, I c)
{
  C buf[32];
  int k=y;
  S b= 0==c?"%.*g":1==c?"%.*f":"%.*e";// %#.*g ??
  I n=sprintf(buf,b,k,x);
  K z=newK(-3,n);
  if(z)memcpy(kC(z),buf,n);
  R z;
}
Z I ItoA(S buf, I n)
{
    int   sign = 0;
    int   len;
    int   docpy = 0;
    char  *ptr;
    C   tmp[32];

    if (n < 0)
    { sign = 1;
      n = -n;
    }
    
         if (n <         10LL) ptr = &buf[len = 2 + sign];
    else if (n <        100LL) ptr = &buf[len = 3 + sign];
    else if (n <       1000LL) ptr = &buf[len = 4 + sign];
    else if (n <      10000LL) ptr = &buf[len = 5 + sign];
    else if (n <     100000LL) ptr = &buf[len = 6 + sign];
    else if (n <    1000000LL) ptr = &buf[len = 7 + sign];
    else if (n <   10000000LL) ptr = &buf[len = 8 + sign];
    else if (n <  100000000LL) ptr = &buf[len = 9 + sign];
    else if (n < 1000000000LL) ptr = &buf[len =10 + sign];
    else if (8 == sizeof(I))
    {
           if (n <         10000000000LL) ptr = &buf[len =11 + sign];
      else if (n <        100000000000LL) ptr = &buf[len =12 + sign];
      else if (n <       1000000000000LL) ptr = &buf[len =13 + sign];
      else if (n <      10000000000000LL) ptr = &buf[len =14 + sign];
      else if (n <     100000000000000LL) ptr = &buf[len =15 + sign];
      else if (n <    1000000000000000LL) ptr = &buf[len =16 + sign];
      else if (n <   10000000000000000LL) ptr = &buf[len =17 + sign];
      else if (n <  100000000000000000LL) ptr = &buf[len =18 + sign];
      else if (n < 1000000000000000000LL) ptr = &buf[len =19 + sign];
      else
      { ptr = &tmp[32];
        docpy = 1;
      }
    }
    else
    { ptr = &tmp[32];
      docpy = 1;
    }

    *--ptr = '\0';
    do
    { *--ptr = '0' + (n % 10);
      n /= 10;
    } while (n);
    
    if (sign)
      *--ptr = '-';

    if (docpy)
      memmove(buf, ptr, len = &tmp[31] - ptr + 1);

    return --len;
}
Z K formatI(I x)
{
  C buf[72];

  I n=ItoA(buf,x);
  K z=newK(-3,n);
  if(z)memcpy(kC(z),buf,n);
  R z;
}
K format(K a)
{
  I at=a->t, an=a->n;
  K z;
  if(-3==at)R ci(a);
  else if(3==at){z=kclone(a); z->t=-3; R z;} // KLONE: OK
  else if(7==at)R formatFn(a);
  else if(6==at)R newK(-3,0);
  else if(5==at)R formatS(sp(".(..)"));//Beats me -- this has a similar signature to a _hash
  else if(4==at)R formatS(*kS(a));
  else if(2==at)R formatF(*kF(a),PP,0);
  else if(1==at)R formatI(*kI(a));
  U(z=newK(0,an))
  if     ( 0==at)DO(an, if(!(kK(z)[i]=format(kK(a)[i]))){cd(z);R 0;})
  else if(-1==at && an){
    // A 65536-pointer automatic array exceeds a Darwin worker's default
    // stack (512 KiB on 64-bit). Keep the optional cache on the heap,
    // sized to the actual range, with a bounded maximum.
    I minI=*kI(a),maxI=minI;
    DO(an,I u=kI(a)[i];if(u<minI)minI=u;if(u>maxI)maxI=u;)
    size_t n=(size_t)MIN((uI)65535,(uI)maxI-(uI)minI)+1;
    K *str=an>1?calloc(n,sizeof(K)):0;
    DO(an,
      // Unsigned distance avoids overflow at either integer extreme.
      uI x=(uI)kI(a)[i]-(uI)minI;
      K v;
      if(str && x<n && str[x])v=ci(str[x]);
      else{
        v=formatI(kI(a)[i]);
        if(!v){free(str);cd(z);R 0;}
        if(str && x<n)str[x]=v; // borrowed from the result list
      }
      kK(z)[i]=v;
    )
    free(str); // allocation failure simply disables the optional cache
  }
  else if(-2==at)DO(an, if(!(kK(z)[i]=formatF(kF(a)[i],PP,0))){cd(z);R 0;})
  else if(-4==at)DO(an, if(!(kK(z)[i]=formatS(kS(a)[i]))){cd(z);R 0;})
  R z;
}

I NI[]={0,IN,-II,II,II,-II,II};  //0N,-0I,0I,0n,-0i,0i maps to I
F ni[]={0,FN,-FI,FI,FN,-FI,FI};  //maps to F
Z I TNI(I p,C h) //transition function for parsing 0N -0I 0I 0n ...
{
  I c=isblank(h)?0:charpos(" -0NIni",h); //character classes
  if(0==c &&  7>=p)         R   p;
  if(1==c && (0==p || 7==p))R 7-p;
  if(2==c &&  0==p)         R   9;
  if(2==c &&  7==p)         R   8;
  if(3==c && (8==p || 9==p))R   1;
  if(4==c && (8==p || 9==p))R p-6;
  if(5==c && (8==p || 9==p))R   4;
  if(6==c && (8==p || 9==p))R p-3;
  R 10;
}

Z I parseNI(S s,I n){I i=0,p=0; while(i<n && *s)p=TNI(p,*s++); R p<7?p:0;}
Z F tround(F f){F d=FF(f); R (d>0&&!FC(d,1))||(d<0&&!FC(d,0))?ceil(f):floor(f);}

//TODO: Really weird:  run '`g $ 99' run '. _d' see entry '(`s4;99;) in the `.k K-Tree
//      also run '`s $ 1.0' -> domain error
//TODO: oom all
K dollar(K a, K b) //form/format_dyadic
{
  I at=a->t, an=a->n, bt=b->t, bn=b->n;
#ifdef KONA_GUI
  if(at==4 && (!strcmp(*kS(a),"show") || !strcmp(*kS(a),"hide"))){
    if(inThreadTask())R kerr("parallel side effect");
    if(gui_debugging())R kerr("display unavailable during debugger inspection");
    int show=!strcmp(*kS(a),"show");
    if(bt!=4 && bt!=-4){if(show)R gui_show_value(b);R TE;}
    DO(bn,const char *p=gui_path(kS(b)[i]);if(!p)R 0;if(show)gui_request(p);else gui_hide(p);)
    R _n();
  }
#endif
  K z=0;
  I x = (at <=0 && -3 != at), y = (bt <=0 && -3 != bt);
  P(x && y && an!=bn,LE)

  if(x || y)
  {
    a=x?promote(a):ci(a); //-3
    b=y?promote(b):ci(b); //-3
    z=a&&b?newK(0,x?a->n:b->n):0;
    if(z){
      K q,a1,b1,ht=0,dat;uI p=0,ndat=0;int chk=1,pr=1;
      DO(z->n,
        q=0;a1=x?kK(a)[i]:a;b1=y?kK(b)[i]:b;
        if(rc(b1)>rc(b)){
          // if(pr){fprintf(stderr,"DBG: rc(b1)>rc(b)\n");pr=0;}
          if(!ht){ht=newH(-4,32768);dat=newH(-4,32768);}
          if(chk&&!hgI(ht,(uI)b1>>KP_MIN,(I)b1,&p)){
	    if(2*ndat<ht->n){
              ndat++;kK(ht)[p]=b1;q=(kK(dat)[p]=dollar(a1,b1));
            }else chk=0;
          }else q=ci(kK(dat)[p]);
        }
        if(!q)q=dollar(a1,b1);
        M(q,z,a,b) kK(z)[i]=q);
      if(ht){cd(dat);cd(ht);}
    }
    cd(a);cd(b);
    R demote(z);
  }

  if(1==at && *kI(a)) //"Format (Dyadic)"
  {
    K c;
    U(c=format(b))
    I m=*kI(a);
    z=newK(-3,ABS(m));M(c,z)
    if(z->n < c->n) DO(z->n, kC(z)[i]='*')//K3.2
    else
    {
      I k=m>0?m-c->n:0;
      DO(z->n,kC(z)[i]=' ');
      DO(c->n,kC(z)[i+k]=kC(c)[i])
    }
    cd(c);
    R z;
  }

  if(2==at) //"Format (Dyadic)"
  {
    F f=*kF(a);
    if(2==bt || 1==bt)
    {
      K c,d;
      U(c=Ki(f))
      d=formatF(2==bt?*kF(b):*kI(b), ((I)tround(fabs(f)*10))%10, signbit(f)?2:1);
      if(d)z=dollar(c,d);
      cd(c);cd(d);
      R z;
    }
  }

  if(3==ABS(bt)) //"Form"
  {
    K z=0;
    if(3==bt) b=enlist(b);//mm/o

         if(4==at && !strlen(*kS(a))) z=formKsCS(CSK(b));
    else if(3==ABS(at))               z=ci(b);
    else if(2==at)                    z=formKfCS(CSK(b)); //Had '&& 0.0 == *kF(a)' here but the manual is wrong
    else if(1==at && !*kI(a))         z=formKiCS(CSK(b));
    //if(5<=at)
    if(3==bt) cd(b);
    R z;//TODO: Else parse-execute (6,7, looks like for 5, maybe 4 too???)
  }

  R TE;
}
