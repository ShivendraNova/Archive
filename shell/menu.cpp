#include <memory>
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <wrl.h>
#include <string>
#include <vector>
using namespace Microsoft::WRL;
using Classic=RuntimeClassFlags<ClassicCom>;
static HMODULE module;
static const wchar_t *labels[]={L"Archive",L"Open with Archive",L"Extract files...",L"Extract to named folder",L"Extract Here",L"Test archive",L"Add to archive..."};
static const wchar_t *modes[]={L"",L"--open",L"--extract",L"--named",L"--here",L"--test",L"--pack"};
static std::wstring app(){
    wchar_t buf[32768];
    DWORD n=GetModuleFileNameW(module,buf,32768);
    if(!n || n>=32768)return {};
    std::wstring p(buf,n);
    return p.substr(0,p.rfind(L'\\')+1)+L"Archive.exe";
}
class Commands : public RuntimeClass<Classic,IEnumExplorerCommand>{
public:
    std::vector<ComPtr<IExplorerCommand>> items;
    size_t pos=0;
    HRESULT STDMETHODCALLTYPE Next(ULONG count,IExplorerCommand **out,ULONG *got) override{
        if(!out || (!got && count!=1))return E_POINTER;
        ULONG n=0;
        while(n<count && pos<items.size())items[pos++].CopyTo(&out[n++]);
        if(got)*got=n;
        return n==count?S_OK:S_FALSE;
    }
    HRESULT STDMETHODCALLTYPE Skip(ULONG n) override{
        if(n>items.size()-pos){pos=items.size();return S_FALSE;}
        pos+=n;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Reset() override{pos=0;return S_OK;}
    HRESULT STDMETHODCALLTYPE Clone(IEnumExplorerCommand **out) override{
        if(!out)return E_POINTER;
        auto copy=Make<Commands>();if(!copy)return E_OUTOFMEMORY;
        try{copy->items=items;}catch(...){return E_OUTOFMEMORY;}
        copy->pos=pos;return copy.CopyTo(out);
    }
};
class __declspec(uuid("2D91049E-1DA7-4BFC-92DB-94F4F65A26C4")) ArchiveMenu final :
    public RuntimeClass<Classic,IExplorerCommand>{
public:
    int index=0;
    HRESULT STDMETHODCALLTYPE GetTitle(IShellItemArray*,LPWSTR *out) override{return SHStrDupW(labels[index],out);}
    HRESULT STDMETHODCALLTYPE GetIcon(IShellItemArray*,LPWSTR *out) override try{
        return SHStrDupW((app()+L",0").c_str(),out);
    }catch(...){return E_OUTOFMEMORY;}
    HRESULT STDMETHODCALLTYPE GetToolTip(IShellItemArray*,LPWSTR *out) override{*out=nullptr;return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetCanonicalName(GUID *id) override{*id=__uuidof(ArchiveMenu);id->Data1+=index;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetState(IShellItemArray *set,BOOL,EXPCMDSTATE *state) override{
        *state=ECS_HIDDEN;
        DWORD count=0;ComPtr<IShellItem> item;
        if(!set || FAILED(set->GetCount(&count)) || count!=1 || FAILED(set->GetItemAt(0,&item)))return S_OK;
        SFGAOF attrs=0;
        if(FAILED(item->GetAttributes(SFGAO_FILESYSTEM|SFGAO_FOLDER,&attrs)) || !(attrs&SFGAO_FILESYSTEM))return S_OK;
        if(index && index!=6){
            PWSTR path=nullptr;
            if(FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&path)))return S_OK;
            bool dir=PathIsDirectoryW(path);
            CoTaskMemFree(path);if(dir)return S_OK;
        }
        *state=ECS_ENABLED;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Invoke(IShellItemArray *set,IBindCtx*) override try{
        ComPtr<IShellItem> item;
        if(!index || !set || FAILED(set->GetItemAt(0,&item)))return E_INVALIDARG;
        PWSTR path=nullptr;
        if(FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&path)))return E_FAIL;
        std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> holder(path,CoTaskMemFree);
        std::wstring file(path);
        if(file.empty() || file.back()==L'\\' || file.find(L'"')!=std::wstring::npos)return E_INVALIDARG;
        auto exe=app();if(exe.empty())return E_FAIL;
        auto args=std::wstring(modes[index])+L" \""+file+L"\"";
        auto result=ShellExecuteW(nullptr,L"open",exe.c_str(),args.c_str(),nullptr,SW_SHOWNORMAL);
        return reinterpret_cast<INT_PTR>(result)>32?S_OK:E_FAIL;
    }catch(...){return E_OUTOFMEMORY;}
    HRESULT STDMETHODCALLTYPE GetFlags(EXPCMDFLAGS *flags) override{*flags=index?ECF_DEFAULT:ECF_HASSUBCOMMANDS;return S_OK;}
    HRESULT STDMETHODCALLTYPE EnumSubCommands(IEnumExplorerCommand **out) override try{
        *out=nullptr;if(index)return E_NOTIMPL;
        auto list=Make<Commands>();if(!list)return E_OUTOFMEMORY;
        for(int i=1;i<=6;i++){
            auto child=Make<ArchiveMenu>();if(!child)return E_OUTOFMEMORY;
            child->index=i;list->items.push_back(child);
        }
        return list.CopyTo(out);
    }catch(...){return E_OUTOFMEMORY;}
};
CoCreatableClass(ArchiveMenu);
BOOL WINAPI DllMain(HINSTANCE h,DWORD reason,LPVOID){
    if(reason==DLL_PROCESS_ATTACH){module=h;DisableThreadLibraryCalls(h);}
    return TRUE;
}
STDAPI DllGetClassObject(REFCLSID cls,REFIID iid,void **out){return Module<InProc>::GetModule().GetClassObject(cls,iid,out);}
STDAPI DllCanUnloadNow(){return Module<InProc>::GetModule().Terminate()?S_OK:S_FALSE;}
