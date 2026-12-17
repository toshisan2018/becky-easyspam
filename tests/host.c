/* Isolated ABI smoke test: exports the subset of official BKA APIs used by EasySpam. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
static char root[2048];
__declspec(dllexport) UINT WINAPI BKA_RegisterCommand(LPCSTR comment,int type,void (WINAPI *callback)(HWND,LPARAM)) { (void)comment;(void)type;(void)callback;return 100; }
__declspec(dllexport) LPCSTR WINAPI BKA_GetDataFolder(void) { return root; }
__declspec(dllexport) LPCSTR WINAPI BKA_GetCurrentMailBox(void) { return "11111111.mb\\"; }
__declspec(dllexport) LPCSTR WINAPI BKA_GetCurrentFolder(void) { return "11111111.mb\\Spam\\"; }
__declspec(dllexport) int WINAPI BKA_GetNextMail(int start,LPSTR id,int cap,BOOL selected) { (void)start;(void)id;(void)cap;(void)selected; return -1; }
__declspec(dllexport) LPSTR WINAPI BKA_GetSource(LPCSTR id) { (void)id;return NULL; }
__declspec(dllexport) void WINAPI BKA_Free(void *p) { (void)p; }
__declspec(dllexport) int WINAPI BKA_MoveMessages(LPCSTR folder,LPCSTR id,BOOL copy) { (void)folder;(void)id;(void)copy;return 0; }
static void key_for(const char *s,char key[512]) {
    static const char hex[]="0123456789abcdef"; size_t i; key[0]='S';key[1]='_';
    for(i=0;s[i];++i) { key[2+2*i]=hex[((unsigned char)s[i])>>4];key[3+2*i]=hex[s[i]&15]; } key[2+2*i]=0;
}
static int failed=0, total=0;
static void check(int pass,const char *name) { ++total; if(!pass) { ++failed;printf("FAIL %s\n",name); } }
int main(int argc,char **argv) {
    char full[2048],ini[2048],key[512];
    typedef int (WINAPI *Filter)(LPCSTR,LPCSTR,int*,char**);
    typedef int (WINAPI *Start)(void);
    typedef int (WINAPI *Menu)(HWND,HMENU,int);
    typedef struct { char name[80],vendor[80],version[80],description[256]; } PI;
    typedef int (WINAPI *Info)(PI*);
    if(argc!=3 || strlen(argv[2])>1500) return 2;
    strcpy(root,argv[2]);
    HMODULE dll=LoadLibraryA(argv[1]);
    if(!dll) { printf("LoadLibrary error: %lu\n",GetLastError());return 3; }
    Start start=(Start)GetProcAddress(dll,"BKC_OnStart");
    Filter filter=(Filter)GetProcAddress(dll,"BKC_OnBeforeFilter2");
    Menu menu=(Menu)GetProcAddress(dll,"BKC_OnMenuInit");
    Info info=(Info)GetProcAddress(dll,"BKC_OnPlugInInfo");
    if(!start || !filter || !menu || !info) { puts("Missing undecorated SDK callback export");return 4; }
    check(start()==0,"start");
    PI pi; memset(&pi,0,sizeof(pi)); info(&pi);
    check(pi.name[0] && pi.vendor[0] && !strcmp(pi.version,"0.1.0"),"plugin metadata ABI");
    HMENU list=CreatePopupMenu(); menu(NULL,list,1);
    check(GetMenuItemCount(list)==1 && GetMenuItemCount(GetSubMenu(list,0))==2,"list context submenu");
    DestroyMenu(list);
    HMENU tree=CreatePopupMenu(); menu(NULL,tree,2);
    check(GetMenuItemCount(tree)==1,"tree context command"); DestroyMenu(tree);
    snprintf(full,sizeof(full),"%s\\11111111.mb",root); CreateDirectoryA(full,NULL);
    snprintf(full,sizeof(full),"%s\\11111111.mb\\Spam Folder",root); CreateDirectoryA(full,NULL);
    snprintf(ini,sizeof(ini),"%s\\EasySpam\\settings.ini",root);
    WritePrivateProfileStringA("Mailbox:11111111.mb","Target","11111111.mb\\Spam Folder\\",ini);
    key_for("a@example.com",key);
    WritePrivateProfileStringA("Mailbox:11111111.mb",key,"1",ini);
    int action=-77; char *param=NULL;
    check(filter("From: A <a@EXAMPLE.com>\r\n\r\nbody","11111111.mb\\",&action,&param)==2 && action==0 && param && !strcmp(param,"11111111.mb\\Spam Folder\\"),"blocked sender moves to configured folder including spaces");
    action=-77;param=NULL;
    check(filter("From: a@example.com.evil\r\n\r\n","11111111.mb\\",&action,&param)==0 && action==-77 && !param,"exact match rejects suffix");
    check(filter("From: b@example.com\r\n\r\n","11111111.mb\\",&action,&param)==0,"unknown sender");
    check(filter("From: a@example.com\r\n\r\n","22222222.mb\\",&action,&param)==0,"mailbox isolation");
    check(filter("From: a@example.com\r\nFrom: b@example.com\r\n\r\n","11111111.mb\\",&action,&param)==0,"ambiguous header leaves normal rules");
    WritePrivateProfileStringA("Mailbox:11111111.mb",key,NULL,ini);
    check(filter("From: a@example.com\r\n\r\n","11111111.mb\\",&action,&param)==0,"unregister persisted");
    WritePrivateProfileStringA("Mailbox:11111111.mb",key,"1",ini);
    FreeLibrary(dll);
    dll=LoadLibraryA(argv[1]);
    start=(Start)GetProcAddress(dll,"BKC_OnStart"); filter=(Filter)GetProcAddress(dll,"BKC_OnBeforeFilter2");
    start();
    check(filter("From: a@example.com\r\n\r\n","11111111.mb\\",&action,&param)==2,"blocklist survives DLL reload");
    WritePrivateProfileStringA("Mailbox:11111111.mb","Target","22222222.mb\\Spam Folder\\",ini);
    check(filter("From: a@example.com\r\n\r\n","11111111.mb\\",&action,&param)==0,"cross mailbox target refused");
    WritePrivateProfileStringA("Mailbox:11111111.mb","Target","11111111.mb\\!!!!Inbox\\",ini);
    snprintf(full,sizeof(full),"%s\\11111111.mb\\!!!!Inbox",root); CreateDirectoryA(full,NULL);
    check(filter("From: a@example.com\r\n\r\n","11111111.mb\\",&action,&param)==0,"standard inbox destination refused");
    WritePrivateProfileStringA("Mailbox:11111111.mb","Target","11111111.mb\\Missing\\",ini);
    check(filter("From: a@example.com\r\n\r\n","11111111.mb\\",&action,&param)==0,"missing target leaves normal rules");
    WritePrivateProfileStringA("Mailbox:11111111.mb","Target","11111111.mb\\..\\Other\\",ini);
    check(filter("From: a@example.com\r\n\r\n","11111111.mb\\",&action,&param)==0,"path traversal refused");
    FreeLibrary(dll);
    printf("DLL host tests: %d passed, %d failed\n",total-failed,failed);
    return failed?1:0;
}
