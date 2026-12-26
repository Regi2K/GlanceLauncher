/* Glance: a tiny Game Glance-style launcher (SDL2, software rendered) */
#include <SDL.h>
#include <SDL_ttf.h>
#include <SDL_image.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#else
#include <unistd.h>
#include <sys/wait.h>
#include <sys/prctl.h>
#endif

typedef struct { char name[128], exec[1024], dir[512], hero[512], logo[512], store[32], desc[1200];
                 float main, extras, full; long played; } Game;
static Game G[256];
static int N, cur, page, focus;
static SDL_Window *win; static SDL_Renderer *ren; static SDL_Texture *hero, *logo;
static float S; static int W, H;
static char font[512];
static const SDL_Color WHITE={255,255,255,255}, GREY={185,188,195,255}, TAN={207,170,130,255}, DARK={45,32,20,255};

static void load(void) {
    char l[1400]; FILE *f = fopen("games.ini", "r"); Game *g = 0; N = 0;
    while (f && fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0; if (!memcmp(l,"\xEF\xBB\xBF",3)) memmove(l,l+3,strlen(l+3)+1);
        if (l[0]=='[' && N<256) { g=&G[N++]; memset(g,0,sizeof *g); sscanf(l+1,"%127[^]]",g->name); continue; }
        char *v = strchr(l,'='); if (!v) continue; *v++ = 0;
        if (!g) { if (!strcmp(l,"font")) snprintf(font,sizeof font,"%s",v); continue; }
#define STR(k) else if (!strcmp(l,#k)) snprintf(g->k,sizeof g->k,"%s",v);
        if (0) {} STR(exec) STR(dir) STR(hero) STR(logo) STR(store) STR(desc)
        else if (!strcmp(l,"main")) g->main=atof(v);
        else if (!strcmp(l,"extras")) g->extras=atof(v);
        else if (!strcmp(l,"full")) g->full=atof(v);
    }
    if (f) fclose(f);
    if ((f = fopen("playtime.txt","r"))) {            /* last line per game wins */
        while (fgets(l,sizeof l,f)) { char *t=strchr(l,'\t'); if (!t) continue; *t=0;
            for (int i=0;i<N;i++) if (!strcmp(G[i].name,l)) G[i].played=atol(t+1); }
        fclose(f);
    }
    if (cur>=N) cur=0;
}

static void drop_art(void) { if (hero) SDL_DestroyTexture(hero); if (logo) SDL_DestroyTexture(logo); hero=logo=0; }

/* scale once to the size actually shown, so full-size art is never kept */
static SDL_Texture *art(const char *path, int w, int h, int cover) {
    SDL_Surface *s = *path ? IMG_Load(path) : 0; if (!s) return 0;
    float a=(float)w/s->w, b=(float)h/s->h, k = cover ? (a>b?a:b) : (a<b?a:b);
    int dw=s->w*k, dh=s->h*k;
    SDL_Surface *c=SDL_ConvertSurfaceFormat(s,SDL_PIXELFORMAT_ARGB8888,0); SDL_FreeSurface(s);
    SDL_Surface *d=SDL_CreateRGBSurfaceWithFormat(0,cover?w:dw,cover?h:dh,32,SDL_PIXELFORMAT_ARGB8888);
    SDL_Rect r={cover?(w-dw)/2:0, cover?(h-dh)/2:0, dw, dh};
    SDL_SetSurfaceBlendMode(c,SDL_BLENDMODE_NONE); SDL_BlitScaled(c,0,d,&r); SDL_FreeSurface(c);
    SDL_Texture *t=SDL_CreateTextureFromSurface(ren,d); SDL_FreeSurface(d);
    SDL_SetTextureBlendMode(t,SDL_BLENDMODE_BLEND); return t;
}
static void load_art(void) {
    drop_art(); if (!N) return;
    hero=art(G[cur].hero,W,H,1); logo=art(G[cur].logo,340*S,190*S,0);
}

/* rounded rectangle, coordinates in the 819px-high design space */
static void box(float x,float y,float w,float h,float r,int R,int Gc,int B,int A) {
    x=(int)(x*S); y=(int)(y*S); w=(int)(w*S); h=(int)(h*S); r*=S; SDL_SetRenderDrawColor(ren,R,Gc,B,A);
    for (int i=0;i<(int)h;i++) {
        float d = i<r ? r-i-.5f : i>h-r ? i-(h-r)+.5f : 0;
        float in = d>0 ? r-SDL_sqrtf(r*r>d*d ? r*r-d*d : 0) : 0;
        SDL_FRect q={x+in,y+i,w-2*in,1}; SDL_RenderFillRectF(ren,&q);
    }
}
/* fonts are opened per draw; redraws are rare, so nothing stays cached */
static float text(const char *s,float x,float y,int size,SDL_Color c,float wrap) {
    if (!*s) return 0;
    TTF_Font *f=TTF_OpenFont(font,size*S); if (!f) return 0;
    SDL_Surface *u = wrap ? TTF_RenderUTF8_Blended_Wrapped(f,s,c,wrap*S) : TTF_RenderUTF8_Blended(f,s,c);
    float w=0;
    if (u) { SDL_Texture *t=SDL_CreateTextureFromSurface(ren,u); SDL_Rect r={x*S,y*S,u->w,u->h};
        SDL_RenderCopy(ren,t,0,&r); w=u->w/S; SDL_DestroyTexture(t); SDL_FreeSurface(u); }
    TTF_CloseFont(f); return w;
}

static void draw(void) {
    SDL_GetRendererOutputSize(ren,&W,&H); S=H/819.f; float vw=W/S; char b[256];
    SDL_SetRenderDrawColor(ren,16,19,24,255); SDL_RenderClear(ren);
    if (hero) SDL_RenderCopy(ren,hero,0,0);
    for (int y=300*S;y<H;y++) { SDL_SetRenderDrawColor(ren,6,8,12,(int)((y/S-300)*220/519));
        SDL_Rect q={0,y,W,1}; SDL_RenderFillRect(ren,&q); }
    if (page) box(0,0,vw,819,0,8,10,14,215);

    time_t now=time(0); int pct; SDL_GetPowerInfo(0,&pct);
    strftime(b,64,"%H:%M",localtime(&now));
    if (pct>=0) sprintf(b+strlen(b),"    %d%%",pct);
    box(vw-180,8,160,32,16,10,12,16,170); text(b,vw-162,14,15,WHITE,0);

    if (!N) text("No games yet. Press S to edit games.ini.",40,380,26,WHITE,0);
    else if (!page) {
        Game *g=&G[cur];
        if (logo) { int w,h; SDL_QueryTexture(logo,0,0,&w,&h); SDL_Rect r={28*S,455*S-h,w,h}; SDL_RenderCopy(ren,logo,0,&r); }
        else text(g->name,28,360,48,WHITE,vw-60);
        if (focus==0) box(21,475,350,68,34,255,255,255,255);
        box(24,478,344,62,31,TAN.r,TAN.g,TAN.b,255);
        text("\xE2\x96\xB6",52,498,18,DARK,0); text("Play",84,494,23,DARK,0);
        if (focus==1) box(381,478,62,62,31,255,255,255,255);
        box(384,481,56,56,28,25,28,34,235); text("\xE2\x9A\x99",399,492,26,WHITE,0);
        if (*g->store) { box(vw-150,492,126,34,17,10,12,16,185); text(g->store,vw-130,499,15,WHITE,0); }

        float half=(vw-68)/2, rx=44+half;
        box(24,576,half,178,14,12,15,20,185); box(rx,576,half,178,14,12,15,20,185);
        text("Play time",48,594,13,GREY,0);
        sprintf(b,"%.1f h",g->played/3600.0); text(b,48,614,30,WHITE,0);
        snprintf(b,200,"%s%s",g->desc,strlen(g->desc)>199?"\xE2\x80\xA6":""); text(b,48,664,15,GREY,half-48);

        text("HowLongToBeat",rx+24,594,13,GREY,0);
        float t[3]={g->main,g->extras,g->full}, hrs=g->played/3600.f, goal=0;
        const char *lab[3]={"Main","+ Extras","100%"};
        for (int i=0;i<3;i++) {
            int next = !goal && t[i]>hrs; if (next) goal=t[i];
            text(lab[i],rx+24+i*120,620,13,GREY,0);
            if (t[i]>0) sprintf(b,"%.1f h",t[i]); else strcpy(b,"--");
            text(b,rx+24+i*120,640,28,next?TAN:WHITE,0);
        }
        if (goal && g->played) {
            box(rx+24,692,half-48,8,4,60,64,72,255);
            box(rx+24,692,(half-48)*hrs/goal,8,4,TAN.r,TAN.g,TAN.b,255);
            sprintf(b,"%.1f h left",goal-hrs); text(b,rx+24,712,15,GREY,0);
        } else text(g->played?(goal?"":"Past every target"):"Not played yet",rx+24,696,15,GREY,0);
    } else {
        Game *g=&G[cur];
        text("Game info",48,70,30,WHITE,0); text(g->name,48,130,22,TAN,0);
        text(g->desc,48,175,18,WHITE,vw>960?860:vw-96);
        text(g->exec,48,700,13,GREY,vw-96);
    }
    box(0,780,vw,39,0,0,0,0,255);
    snprintf(b,200,"LB / RB   %d of %d",N?cur+1:0,N); text(b,28,790,14,GREY,0);
    text(page?"B  Back":"A  Select    \xE2\x86\x93  Game info    B  Quit",vw-330,790,14,WHITE,0);
    SDL_RenderPresent(ren);
}

static void save_time(Game *g,long secs) {
    FILE *f=fopen("playtime.txt","a");
    if (f) { fprintf(f,"%s\t%ld\n",g->name,g->played+secs); fclose(f); }
}

static int open_ui(void) {
    SDL_SetHint("SDL_WINDOWS_DPI_AWARENESS","permonitorv2");
    SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION,"0");
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS,"0");
    if (SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER) || TTF_Init()) return 0;
    Uint32 fl = getenv("GLANCE_WINDOW") ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP;
    win=SDL_CreateWindow("Glance",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,1456,819,fl|SDL_WINDOW_RESIZABLE);
    ren=SDL_CreateRenderer(win,-1,SDL_RENDERER_SOFTWARE); if (!ren) return 0;
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
    SDL_GetRendererOutputSize(ren,&W,&H); S=H/819.f; return 1;
}
static void close_ui(void) { drop_art(); SDL_DestroyRenderer(ren); SDL_DestroyWindow(win); TTF_Quit(); IMG_Quit(); SDL_Quit(); }

#ifdef _WIN32
static void run_game(Game *g) {
    static WCHAR cmd[1100], dir[520], exe[1100];
    MultiByteToWideChar(CP_UTF8,0,g->exec,-1,cmd,1100);
    MultiByteToWideChar(CP_UTF8,0,g->dir,-1,dir,520);
    if (!*dir) {                       /* default to the folder the exe is in */
        WCHAR *p=cmd+(*cmd==L'"'), *end=wcschr(p,*cmd==L'"'?L'"':L' ');
        int n=end?(int)(end-p):(int)wcslen(p); wcsncpy(exe,p,n); exe[n]=0;
        for (WCHAR *q=exe;*q;q++) if (*q==L'/') *q=L'\\';
        WCHAR *slash=wcsrchr(exe,L'\\'); if (slash) { *slash=0; wcsncpy(dir,exe,519); }
    }
    STARTUPINFOW si={sizeof si}; PROCESS_INFORMATION pi;
    HANDLE job=CreateJobObjectW(0,0), port=CreateIoCompletionPort(INVALID_HANDLE_VALUE,0,0,1);
    JOBOBJECT_ASSOCIATE_COMPLETION_PORT a={job,port};
    SetInformationJobObject(job,JobObjectAssociateCompletionPortInformation,&a,sizeof a);
    time_t t0=time(0);
    if (CreateProcessW(0,cmd,0,0,0,CREATE_SUSPENDED,0,*dir?dir:0,&si,&pi)) {
        AssignProcessToJobObject(job,pi.hProcess); ResumeThread(pi.hThread);
        EmptyWorkingSet(GetCurrentProcess());
        DWORD msg; ULONG_PTR key; LPOVERLAPPED ov;
        while (GetQueuedCompletionStatus(port,&msg,&key,&ov,INFINITE) && msg!=JOB_OBJECT_MSG_ACTIVE_PROCESS_ZERO);
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        save_time(g,time(0)-t0);
    } else {
        char m[200]; snprintf(m,sizeof m,"Could not start the game (Windows error %lu). Check exec= in games.ini.",GetLastError());
        MessageBoxA(0,m,"Glance",MB_ICONWARNING);
    }
    CloseHandle(job); CloseHandle(port);
}
#endif

int main(int argc,char **argv) {
    char *base=SDL_GetBasePath(); static char self[1024];
#ifdef _WIN32
    { WCHAR wb[1024]; MultiByteToWideChar(CP_UTF8,0,base,-1,wb,1024); SetCurrentDirectoryW(wb); }
    strcpy(font,"C:/Windows/Fonts/seguisym.ttf");
#else
    if (chdir(base)) return 1;
    ssize_t n=readlink("/proc/self/exe",self,sizeof self-1); if (n<0) return 1; self[n]=0;
    strcpy(font,"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
#endif
    SDL_free(base); load();
    if (argc>2) cur=atoi(argv[2]);
    if (cur<0||cur>=N) cur=0;
#ifndef _WIN32
    /* waiting mode: SDL is never initialised, so no window and no GPU memory */
    if (argc>2 && !strcmp(argv[1],"--run") && N) {
        Game *g=&G[cur]; time_t t0=time(0);
        prctl(PR_SET_CHILD_SUBREAPER,1);   /* also wait for what a game launcher spawns */
        if (!fork()) {
            if (*g->dir && chdir(g->dir)) _exit(1);
            execl("/bin/sh","sh","-c",g->exec,(char*)0); _exit(127);
        }
        while (wait(0)>0);
        save_time(g,time(0)-t0);
        char i[16]; sprintf(i,"%d",cur); execl(self,self,"--at",i,(char*)0); return 1;
    }
#endif
    if (!open_ui()) { fprintf(stderr,"%s\n",SDL_GetError()); return 1; }
    load_art();
    SDL_Event e; int dirty=1, hidden=0;
    for (;;) {
        if (dirty && !hidden) { draw(); dirty=0; }
        if (!SDL_WaitEventTimeout(&e,hidden?1000:30000)) { dirty=1; continue; }
        int play=0, gear=0, step=0, back=0, k=0, btn=-1;
        if (e.type==SDL_QUIT) break;
        else if (e.type==SDL_CONTROLLERDEVICEADDED) SDL_GameControllerOpen(e.cdevice.which);
        else if (e.type==SDL_KEYDOWN) k=e.key.keysym.sym;
        else if (e.type==SDL_CONTROLLERBUTTONDOWN && SDL_GetKeyboardFocus()) btn=e.cbutton.button;
        else if (e.type==SDL_MOUSEBUTTONDOWN) {
            float x=e.button.x/S, y=e.button.y/S;
            if (!page && y>475 && y<543) { play = x>20 && x<372; gear = x>380 && x<445; }
        }
        else if (e.type==SDL_MOUSEWHEEL) { page = e.wheel.y<0; dirty=1; }
        else if (e.type==SDL_WINDOWEVENT) {
            int we=e.window.event;
            if (we==SDL_WINDOWEVENT_MINIMIZED) { hidden=1; drop_art();
#ifdef _WIN32
                EmptyWorkingSet(GetCurrentProcess());
#endif
            }
            else if (we==SDL_WINDOWEVENT_RESTORED && hidden) { hidden=0; load_art(); }
            else if (we==SDL_WINDOWEVENT_SIZE_CHANGED) { SDL_GetRendererOutputSize(ren,&W,&H); S=H/819.f; if (!hidden) load_art(); }
            else if (we==SDL_WINDOWEVENT_FOCUS_GAINED) { load(); load_art(); }
            dirty=1;
        }
        if (k==SDLK_RETURN || btn==SDL_CONTROLLER_BUTTON_A) { if (!page) { play=focus==0; gear=focus==1; } }
        if (k==SDLK_q || k==SDLK_PAGEUP || btn==SDL_CONTROLLER_BUTTON_LEFTSHOULDER) step=-1;
        if (k==SDLK_e || k==SDLK_PAGEDOWN || btn==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) step=1;
        if (k==SDLK_LEFT || btn==SDL_CONTROLLER_BUTTON_DPAD_LEFT) { focus=0; dirty=1; }
        if (k==SDLK_RIGHT || btn==SDL_CONTROLLER_BUTTON_DPAD_RIGHT) { focus=1; dirty=1; }
        if (k==SDLK_DOWN || btn==SDL_CONTROLLER_BUTTON_DPAD_DOWN) { page=1; dirty=1; }
        if (k==SDLK_UP || btn==SDL_CONTROLLER_BUTTON_DPAD_UP) { page=0; dirty=1; }
        if (k==SDLK_ESCAPE || btn==SDL_CONTROLLER_BUTTON_B) back=1;
        if (k==SDLK_s || btn==SDL_CONTROLLER_BUTTON_START) gear=1;
        if (back) { if (!page) break; page=0; dirty=1; }
        if (step && N) { cur=(cur+step+N)%N; load_art(); dirty=1; }
        if (gear) {
#ifdef _WIN32
            WinExec("notepad games.ini",SW_SHOW);
#else
            if (!fork()) { execlp("xdg-open","xdg-open","games.ini",(char*)0); _exit(127); }
#endif
        }
        if (play && N && *G[cur].exec) {
            close_ui();
#ifdef _WIN32
            run_game(&G[cur]); load(); if (!open_ui()) return 1; SDL_RaiseWindow(win); load_art(); dirty=1;
#else
            char i[16]; sprintf(i,"%d",cur); execl(self,self,"--run",i,(char*)0); return 1;
#endif
        }
    }
    close_ui(); return 0;
}
