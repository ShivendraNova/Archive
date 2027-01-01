#include <windows.h>
#include <shlobj.h>
#include <wrl.h>
#include <cstdio>
using Microsoft::WRL::ComPtr;
int wmain(int argc,wchar_t** argv){
    if(argc!=2 || FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 1;
    CLSID id;
    CLSIDFromString(L"{2D91049E-1DA7-4BFC-92DB-94F4F65A26C4}",&id);
    ComPtr<IExplorerCommand> root;
    if(FAILED(CoCreateInstance(id,nullptr,CLSCTX_LOCAL_SERVER,IID_PPV_ARGS(&root))))return 2;
    ComPtr<IShellItem> file;
    if(FAILED(SHCreateItemFromParsingName(argv[1],nullptr,IID_PPV_ARGS(&file))))return 3;
    ComPtr<IShellItemArray> set;
    if(FAILED(SHCreateShellItemArrayFromShellItem(file.Get(),IID_PPV_ARGS(&set))))return 4;
    EXPCMDSTATE state;
    if(FAILED(root->GetState(set.Get(),TRUE,&state)) || state!=ECS_ENABLED)return 5;
    ComPtr<IEnumExplorerCommand> list;
    if(FAILED(root->EnumSubCommands(&list)))return 6;
    for(int i=0;i<6;i++){
        ComPtr<IExplorerCommand> cmd;
        ULONG got=0;
        if(list->Next(1,&cmd,&got)!=S_OK || got!=1)return 7;
        PWSTR title=nullptr;
        if(FAILED(cmd->GetTitle(set.Get(),&title)))return 8;
        wprintf(L"%s\n",title);
        CoTaskMemFree(title);
        if(i==2 && FAILED(cmd->Invoke(set.Get(),nullptr)))return 9;
    }
    return 0;
}
