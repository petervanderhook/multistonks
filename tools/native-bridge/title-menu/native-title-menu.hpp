#pragma once
#include <YYToolkit/YYTK_Shared.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace stonks::titlemenu {
class NativeTitleMenu {
public:
    NativeTitleMenu(YYTK::YYTKInterface*,Aurie::AurieModule*,bool steam,
        std::function<void(const std::string&)>);
    ~NativeTitleMenu();
    bool Install(DWORD engineThread);
    bool BeginDraw(YYTK::CInstance*,DWORD engineThread);
    void EndDraw() noexcept;
    bool CanShutdown()const noexcept;
    bool Shutdown();
    void AfterSubmenu(YYTK::CInstance*,int,YYTK::RValue**);
    void AfterSelect(YYTK::CInstance*,int,YYTK::RValue**);
    bool AdjustFrame(YYTK::CInstance*,int,YYTK::RValue*,double&) noexcept;
    bool MoveCommunityButton(YYTK::CInstance*,int,YYTK::RValue**,void*) noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
// Only around the actual native o_pc_menu Draw0. Never include the custom
// post-CRT form draw, other objects, nested menus or a loaded game controller.
class MenuDrawScope {
public:
    MenuDrawScope(NativeTitleMenu* adapter,YYTK::CInstance* self,DWORD thread)
        :adapter_(adapter && adapter->BeginDraw(self,thread)?adapter:nullptr){}
    ~MenuDrawScope(){if(adapter_)adapter_->EndDraw();}
private:
    NativeTitleMenu* adapter_;
};
}
