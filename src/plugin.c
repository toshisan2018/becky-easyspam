#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "sender.h"

/* ABI declarations verified against RimArts B2PinSDK-26400. ANSI host API. */
#define CAP 2048
typedef void (WINAPI *CommandProc)(HWND, LPARAM);
static UINT (WINAPI *regcmd)(LPCSTR,int,CommandProc);
static LPCSTR (WINAPI *datafolder)(void);
static LPCSTR (WINAPI *currentbox)(void);
static LPCSTR (WINAPI *currentfolder)(void);
static int (WINAPI *nextmail)(int,LPSTR,int,BOOL);
static LPSTR (WINAPI *source)(LPCSTR);
static void (WINAPI *bkfree)(void*);
static int (WINAPI *movemail)(LPCSTR,LPCSTR,BOOL);
static SRWLOCK lock = SRWLOCK_INIT;
static char data[CAP], ini[CAP];
static _Thread_local char filter_target[CAP];

typedef struct { char name[80], vendor[80], version[80], description[256]; } PluginInfo;
static void info(HWND w, LPCWSTR s) { MessageBoxW(w,s,L"Becky! かんたん迷惑メール",MB_OK|MB_ICONINFORMATION); }
static int copystr(char *out, size_t cap, const char *s) {
    size_t n; if (!s) return 0; n = strlen(s); if (n >= cap) return 0;
    memcpy(out,s,n+1); return 1;
}
/* Configuration is written only from commands/start, never during DLL attach. */
static int init_paths(void) {
    char folder[CAP]; size_t n;
    if (ini[0]) return 1;
    if (!copystr(data,sizeof(data),datafolder())) return 0;
    n = strlen(data); if (!n || n + 80 >= sizeof(data)) return 0;
    if (data[n-1] != '\\') strcat(data,"\\");
    snprintf(folder,sizeof(folder),"%sEasySpam",data);
    if (!CreateDirectoryA(folder,NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return 0;
    snprintf(ini,sizeof(ini),"%s\\settings.ini",folder);
    return 1;
}
static int section_for(const char *box, char section[128]) {
    size_t n; if (!box) return 0; n = strlen(box);
    if (n < 5 || n > 100 || box[n-1] != '\\') return 0;
    if (strstr(box,"..") || strchr(box,']') || strchr(box,'[') || strchr(box,'\n') || strchr(box,'\r')) return 0;
    if (strchr(box,'\\') != box+n-1 || strchr(box,'/') || strchr(box,':')) return 0;
    snprintf(section,128,"Mailbox:%.*s",(int)(n-1),box); return 1;
}
static void sender_key(const char *s, char key[512]) {
    static const char hex[] = "0123456789abcdef"; size_t i;
    key[0]='S'; key[1]='_';
    for(i=0;s[i];++i) { key[2+2*i]=hex[((unsigned char)s[i])>>4]; key[3+2*i]=hex[s[i]&15]; }
    key[2+2*i]=0;
}
static int valid_target(const char *box, const char *target) {
    char full[CAP], section[128]; size_t n, b; const char *p, *leaf; DWORD attr;
    if (!section_for(box,section)) return 0;
    n=strlen(target); b=strlen(box);
    if (n <= b || n+strlen(data)>=sizeof(full) || strncmp(box,target,b) || target[n-1]!='\\') return 0;
    if (strstr(target,"..") || strpbrk(target,"?|/:\r\n\t") != NULL) return 0;
    leaf=target+b;
    for(p=target+b; *p; ++p) if(*p=='\\' && p[1]) leaf=p+1;
    if (!strncmp(leaf,"!!!!",4)) return 0; /* refuse Inbox/Outbox/Trash etc. */
    snprintf(full,sizeof(full),"%s%s",data,target);
    attr=GetFileAttributesA(full);
    return attr!=INVALID_FILE_ATTRIBUTES && (attr&FILE_ATTRIBUTE_DIRECTORY)!=0;
}
static int load_target(const char *box, const char *section, char out[CAP]) {
    DWORD n = GetPrivateProfileStringA(section,"Target","",out,CAP,ini);
    return n && n<CAP-1 && valid_target(box,out);
}
static void WINAPI set_target(HWND w, LPARAM unused) {
    char box[128], section[128], target[CAP]; int ok;
    (void)unused;
    if (!copystr(box,sizeof(box),currentbox()) || !section_for(box,section) ||
        !copystr(target,sizeof(target),currentfolder())) return;
    AcquireSRWLockExclusive(&lock);
    ok=init_paths() && valid_target(box,target);
    if(ok) ok=WritePrivateProfileStringA(section,"Target",target,ini);
    ReleaseSRWLockExclusive(&lock);
    info(w,ok ? L"このフォルダを、このメールボックスの迷惑メールの移動先に設定しました。" :
         L"設定できませんでした。自分で作成した「迷惑メール」フォルダを選択してください。標準の受信箱・ごみ箱などは指定できません。");
}
static void selected(HWND w, int registering) {
    char id[CAP], box[128], section[128], target[CAP], sender[255], key[512];
    int pos=-1, done=0, skipped=0, failed=0, moved=0;
    /* Snapshot IDs before moving, because moving changes list indexes. */
    char **ids=NULL; size_t count=0, cap=0, i;
    if(!copystr(box,sizeof(box),currentbox()) || !section_for(box,section)) return;
    AcquireSRWLockExclusive(&lock);
    int ready=init_paths() && (!registering || load_target(box,section,target));
    ReleaseSRWLockExclusive(&lock);
    if(!ready) { info(w,L"先に、左側の迷惑メール用フォルダを選択し、その右クリックメニューで移動先を設定してください。"); return; }
    while((pos=nextmail(pos,id,sizeof(id),TRUE))!=-1) {
        if(count==cap) {
            size_t nc=cap ? cap*2 : 16;
            char **tmp=ids ? HeapReAlloc(GetProcessHeap(),0,ids,nc*sizeof(*ids)) : HeapAlloc(GetProcessHeap(),0,nc*sizeof(*ids));
            if(!tmp) { failed=1; break; } ids=tmp; cap=nc;
        }
        ids[count]=HeapAlloc(GetProcessHeap(),0,strlen(id)+1);
        if(!ids[count]) { failed=1; break; }
        strcpy(ids[count++],id);
    }
    if(!failed) for(i=0;i<count;++i) {
        LPSTR raw;
        if(strncmp(ids[i],box,strlen(box))) { ++skipped; continue; }
        raw=source(ids[i]);
        int parsed=spam_sender(raw,sender); if(raw) bkfree(raw);
        if(!parsed) { ++skipped; continue; }
        sender_key(sender,key);
        AcquireSRWLockExclusive(&lock);
        int saved=WritePrivateProfileStringA(section,key,registering ? "1" : NULL,ini);
        ReleaseSRWLockExclusive(&lock);
        if(!saved) { ++failed; continue; }
        ++done;
        if(registering) {
            if(movemail(target,ids[i],FALSE)==1) ++moved; else ++failed;
        }
    }
    for(i=0;i<count;++i) HeapFree(GetProcessHeap(),0,ids[i]);
    if(ids) HeapFree(GetProcessHeap(),0,ids);
    wchar_t msg[512];
    if(registering) swprintf(msg,512,L"登録処理: %d件\n迷惑メールへ移動: %d件\n差出人を判別できない等で対象外: %d件\n保存・移動の失敗: %d件\n\n登録したアドレスからの新着メールも、このメールボックスの指定フォルダへ振り分けます。",done,moved,skipped,failed);
    else swprintf(msg,512,L"登録解除処理: %d件\n対象外: %d件\n失敗: %d件\n\nメール自体は現在のフォルダに残ります。必要なメールは受信箱へ移動してください。",done,skipped,failed);
    info(w,msg);
}
static void WINAPI register_sender(HWND w, LPARAM p) { (void)p; selected(w,1); }
static void WINAPI unregister_sender(HWND w, LPARAM p) { (void)p; selected(w,0); }
__declspec(dllexport) int WINAPI BKC_OnStart(void) {
    AcquireSRWLockExclusive(&lock); init_paths(); ReleaseSRWLockExclusive(&lock); return 0;
}
__declspec(dllexport) int WINAPI BKC_OnMenuInit(HWND w, HMENU menu, int type) {
    (void)w;
    if(type==1) {
        HMENU sub=CreatePopupMenu();
        UINT a=regcmd("Register selected senders and move to spam",type,register_sender);
        UINT b=regcmd("Unregister selected senders",type,unregister_sender);
        AppendMenuW(sub,MF_STRING,a,L"この差出人を迷惑メールに登録して移動");
        AppendMenuW(sub,MF_STRING,b,L"この差出人の迷惑メール登録を解除");
        AppendMenuW(menu,MF_POPUP,(UINT_PTR)sub,L"かんたん迷惑メール");
    } else if(type==2) {
        UINT a=regcmd("Set current folder as spam destination",type,set_target);
        AppendMenuW(menu,MF_STRING,a,L"このフォルダを迷惑メールの移動先に設定");
    }
    return 0;
}
__declspec(dllexport) int WINAPI BKC_OnBeforeFilter2(LPCSTR message,LPCSTR box,int *action,char **param) {
    char sender[255],key[512],section[128]; int match=0;
    if(!action || !param || !section_for(box,section) || !spam_sender(message,sender)) return 0;
    sender_key(sender,key);
    AcquireSRWLockShared(&lock);
    if(ini[0] && GetPrivateProfileIntA(section,key,0,ini)==1 && load_target(box,section,filter_target)) match=1;
    ReleaseSRWLockShared(&lock);
    if(!match) return 0;
    *action=0; *param=filter_target;
    return 2; /* BKC_FILTER_DONE: subsequent user rules must not move it back. */
}
__declspec(dllexport) int WINAPI BKC_OnPlugInSetup(HWND w) {
    info(w,L"1. 各メールボックスに「迷惑メール」フォルダを作成します。\n2. そのフォルダを選択して右クリックし、移動先に設定します。\n3. メール一覧で対象を選択して右クリック →「かんたん迷惑メール」→ 登録して移動。\n\n複数選択できます。登録はメールボックスごとです。差出人のFromアドレスを大文字小文字を区別せず完全一致で判定します。\n曖昧な差出人・複数のFrom・特殊なアドレスは対象外です。\nPOP受信を想定した試作版です。IMAPの動作と実際のBecky!での動作は未検証です。"); return 1;
}
__declspec(dllexport) int WINAPI BKC_OnPlugInInfo(PluginInfo *p) {
    if(!p) return 0;
    memset(p,0,sizeof(*p)); strcpy(p->name,"EasySpam for Becky! (prototype)");
    strcpy(p->vendor,"Local custom development"); strcpy(p->version,"0.1.0");
    strcpy(p->description,"Per-mailbox sender blocklist with right-click registration. Prototype; real-host verification pending."); return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,LPVOID reserved) {
    (void)module; (void)reserved;
    if(reason==DLL_PROCESS_ATTACH) {
        HMODULE host=GetModuleHandleA(NULL);
#define BIND(var,name) do { *(FARPROC*)&var=GetProcAddress(host,name); if(!var) return FALSE; } while(0)
        BIND(regcmd,"BKA_RegisterCommand"); BIND(datafolder,"BKA_GetDataFolder");
        BIND(currentbox,"BKA_GetCurrentMailBox"); BIND(currentfolder,"BKA_GetCurrentFolder");
        BIND(nextmail,"BKA_GetNextMail"); BIND(source,"BKA_GetSource");
        BIND(bkfree,"BKA_Free"); BIND(movemail,"BKA_MoveMessages");
#undef BIND
    }
    return TRUE;
}
