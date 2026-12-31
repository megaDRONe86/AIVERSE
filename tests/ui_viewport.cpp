// Embedded UI: isolated project files, viewport density and the shared client's data bindings.
#include "engine/ui/UiLayer.h"
#include "apps/client/UiModel.h"
#include "apps/client/UiDebuggerInput.h"
#include <RmlUi/Debugger.h>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <RmlUi/Core.h>
#include <map>
class UiTestDevice final : public aiverse::gfx::Device {
public:
    std::vector<std::pair<int, int>> created;
    int alive = 0;
    aiverse::gfx::DeviceInfo info_;
    std::string err_;
    const aiverse::gfx::DeviceInfo& info() const override { return info_; }
    aiverse::gfx::BufferHandle createBuffer(const aiverse::gfx::BufferDesc&) override { return {}; }
    void updateBuffer(aiverse::gfx::BufferHandle, const void*, size_t, size_t) override {}
    void destroyBuffer(aiverse::gfx::BufferHandle) override {}
    aiverse::gfx::TextureHandle createTexture(const aiverse::gfx::TextureDesc& d) override { created.push_back({d.width, d.height}); ++alive; return {uint32_t(created.size())}; }
    void updateTexture(aiverse::gfx::TextureHandle, int, int, int, int, const void*, int) override {}
    void destroyTexture(aiverse::gfx::TextureHandle) override { --alive; }
    aiverse::gfx::ShaderHandle createShader(const aiverse::gfx::ShaderDesc&) override { return {1}; }
    void destroyShader(aiverse::gfx::ShaderHandle) override {}
    aiverse::gfx::PipelineHandle createPipeline(const aiverse::gfx::PipelineDesc&) override { return {1}; }
    void destroyPipeline(aiverse::gfx::PipelineHandle) override {}
    const std::string& lastError() const override { return err_; }
    void beginFrame(int, int) override {}
    void endFrame() override {}
    void beginPass(const aiverse::gfx::PassDesc&) override {}
    void endPass() override {}
    aiverse::gfx::Rect viewport;
    void setViewport(const aiverse::gfx::Rect& r) override { viewport = r; }
    std::vector<aiverse::gfx::Rect> scissors;
    void setScissor(const aiverse::gfx::Rect& r) override { scissors.push_back(r); }
    void setPipeline(aiverse::gfx::PipelineHandle) override {}
    void setVertexBuffer(aiverse::gfx::BufferHandle, size_t) override {}
    void setIndexBuffer(aiverse::gfx::BufferHandle, size_t) override {}
    void setTexture(int, aiverse::gfx::TextureHandle) override {}
    void setUniforms(int, const void*, size_t) override {}
    void draw(uint32_t, uint32_t) override {}
    void drawIndexed(uint32_t, uint32_t, int32_t, uint32_t) override {}
};
namespace aiverse::platform {
int framebufferWidth() { return 1920; }
int framebufferHeight() { return 1080; }
float dpiScale() { return 1; }
bool isTouchDevice() { return false; }
bool readContentFile(const std::string&, std::string&) { return false; }
std::string clipboardText() { return {}; }
void setClipboardText(const std::string&) {}
int keyboardAsked = 0, keyboardLeft = 0;     // what a phone would hear
bool typing = false;
float keyboardHeight = 0;
void startTextInput(const TextInputArea&) { ++keyboardAsked; typing = true; }
void stopTextInput() { keyboardLeft += typing; typing = false; }
bool textInputActive() { return typing; }
float softKeyboardHeight() { return keyboardHeight; }
}
int testFontEffects(Rml::RenderManager& manager);
int testScreenReader(aiverse::ui::UiLayer& ui);
int testTouchScroll(aiverse::ui::UiLayer& ui);
int main() {
    int errors = 0;
    auto check = [&](bool ok, const char* name) { if(!ok) { std::fprintf(stderr,"FAIL: %s\n",name); ++errors; } };
    UiTestDevice dev;
    aiverse::ui::UiLayer ui;
    std::map<std::string,std::string> files{
        {"engine/ui/keyboard.rml", "<rml><body/></rml>"},
        {"engine/ui/hud.rml", "<rml><body id='fallback'/></rml>"},
        {"ui/hud.rml", R"rml(<rml><head><link type="text/rcss" href="skin.rcss"/></head><body><div data-model="game"><button id="action" data-event-click="act()"/></div></body></rml>)rml"},
        {"ui/clip.rml", R"rml(<rml><head><style>body { margin: 0; } #frame { display: block; position: absolute; left: 10px; top: 20px; width: 200px; height: 200px; transform: scale(0.5); transform-origin: 0 0; }
 #list { position: absolute; left: 40px; top: 60px; width: 100px; height: 80px; overflow: hidden; } #item { display: block; width: 100px; height: 300px; background-color: #00ff00; }</style></head>
 <body><div id="frame"><div id="list"><div id="item"/></div></div></body></rml>)rml"},
        {"ui/skin.rcss", "body { margin: 0; } button { display: block; width: 100dp; height: 40dp; background-color: #ff0000; }"}
    };
    auto read=[&](const std::string& path,std::string& out) { auto i=files.find(path); if(i==files.end())return false; out=i->second; return true; };
    check(ui.init(dev,nullptr,read),"initialization");
    if (!ui.context()) return 1;
    check(testFontEffects(ui.context()->GetRenderManager())==0,"font effect rendering");
    ui.setOnScreenKeyboard(aiverse::ui::UiLayer::OnScreenKeyboard::Never);
    auto c=ui.context()->CreateDataModel("game");
    aiverse::client::UiState bound;
    aiverse::client::bindUiState(c,bound);
    // The real How to play document uses the client translation transform.
    c.RegisterTransformFunc("tr", [](const Rml::VariantList& args) -> Rml::Variant {
        return args.empty() ? Rml::Variant() : args.front();
    });
    int clicks=0;
    c.BindEventCallback("act",[&](Rml::DataModelHandle,Rml::Event&,const Rml::VariantList&){++clicks;});
    auto* doc=ui.loadDocument("hud.rml");
    check(doc && doc->GetElementById("action"),"project overrides engine document");
    ui.setViewport(800,600,2); ui.update();
    check(ui.context()->GetDimensions()==Rml::Vector2i(800,600),"embedded dimensions");
    check(ui.dpRatio()==2,"embedded density");
    auto* button=doc?doc->GetElementById("action"):nullptr;
    check(button && button->GetBox().GetSize(Rml::BoxArea::Content).x==200,"project CSS and dp scaling");
    auto next=bound; next.screen="playing"; next.scriptTitle="support";
    aiverse::client::syncUiState(c.GetModelHandle(),bound,next);
    check(bound.screen=="playing" && bound.scriptTitle=="support","shared model synchronization");
    ui.update();
    auto* same=doc->GetElementById("action");
    aiverse::client::syncUiState(c.GetModelHandle(),bound,next); ui.update();
    check(same==doc->GetElementById("action"),"unchanged model preserves input elements");
    ui.context()->ProcessMouseMove(20,20,0); ui.context()->ProcessMouseButtonDown(0,0); ui.context()->ProcessMouseButtonUp(0,0);
    check(clicks==1,"RML action callback");
    ui.render(); check(dev.viewport.w==800 && dev.viewport.h==600,"render uses embedded target");
    ui.setViewport(360,640,1); ui.update(); ui.render();
    check(dev.viewport.w==360 && dev.viewport.h==640 && ui.dpRatio()==1,"orientation and density change");
    // overflow clipping inside a transformed (scaled) element: the clip mask becomes the scissor of its screen bounds
    if(auto* clip=ui.loadDocument("clip.rml")){
        clip->Show(); ui.update(); dev.scissors.clear(); ui.render();
        bool found=false;
        for(auto& r:dev.scissors) if(r.x==30 && r.y==50 && r.w==50 && r.h==40) found=true;
        if(!found) for(auto& r:dev.scissors) std::fprintf(stderr,"scissor %d %d %d %d\n",r.x,r.y,r.w,r.h);
        check(found,"clip mask under a scale transform -> scissor 30,50 50x40");
        clip->Close(); ui.update();
    } else check(false,"clip document");
    // a new style attribute replaces the previous one (HTML semantics); properties set through the style API stay
    if(doc){
        if(auto* el=doc->GetElementById("action")){
            el->SetAttribute("style","left: 5px; opacity: 0.5;"); ui.update();
            el->SetProperty("top","7px");
            el->SetAttribute("style","opacity: 0.25;"); ui.update();
            check(el->GetLocalStyleProperties().count(Rml::PropertyId::Left)==0,"style attribute drops properties it no longer lists");
            const Rml::Property* op=el->GetLocalProperty(Rml::PropertyId::Opacity);
            check(op && op->Get<float>()==0.25f,"style attribute sets the new value");
            check(el->GetLocalProperty(Rml::PropertyId::Top)!=nullptr,"style API properties survive a style attribute change");
            el->RemoveAttribute("style"); ui.update();
            check(el->GetLocalProperty(Rml::PropertyId::Opacity)==nullptr,"removing the style attribute drops its properties");
        }
    }
    // RmlUi 6.3: a style attribute can also set custom properties and var() shorthands; a new one drops those too
    if(auto* vd=ui.context()->LoadDocumentFromMemory(
           R"(<rml><head><style>#v{display:block;width:var(--w,10px);height:10px;}</style></head><body><div id="v"/></body></rml>)","style-vars")){
        vd->Show(); auto* v=vd->GetElementById("v");
        v->SetAttribute("style","--w: 40px; margin: var(--m, 4px);"); ui.update();
        const bool set=v->GetBox().GetSize().x==40 && v->GetBox().GetEdge(Rml::BoxArea::Margin,Rml::BoxEdge::Left)==4;
        v->SetAttribute("style","opacity: 1;"); ui.update();
        check(set && v->GetBox().GetSize().x==10 && v->GetBox().GetEdge(Rml::BoxArea::Margin,Rml::BoxEdge::Left)==0,
              "style attribute drops custom properties and var() shorthands it no longer lists");
        vd->Close(); ui.update();
    } else check(false,"style-vars document");
    // The shipped "How to play" window stays above a menu that took the focus (RmlUi pulls focused documents to the front)
    {
        for(const char* name:{"howto.rml","theme.rcss"}) {
            std::ifstream in(std::string(AIVERSE_UI_ASSETS)+"/"+name,std::ios::binary);
            files[std::string("ui/")+name]=std::string(std::istreambuf_iterator<char>(in),{});
        }
        files["ui/menu-under.rml"]="<rml><head><style>body{position:absolute;left:0;top:0;right:0;bottom:0;} #open{display:block;width:100%;height:100%;}</style></head><body><button id='open'/></body></rml>";
        auto* menu=ui.loadDocument("menu-under.rml"); auto* howto=ui.loadDocument("howto.rml");
        check(menu && howto,"menu and How to play documents");
        if(menu && howto) {
            menu->Show(); howto->Show(); ui.update();
            const Rml::Vector2f middle(ui.context()->GetDimensions().x*.5f,ui.context()->GetDimensions().y*.5f);
            auto top=[&]{ auto* e=ui.context()->GetElementAtPoint(middle); return e?e->GetOwnerDocument():nullptr; };
            check(top()==menu,"a closed How to play window lets the pointer through");
            menu->GetElementById("open")->Focus();
            auto open=bound; open.hasHowto=open.howtoOpen=true;
            aiverse::client::syncUiState(c.GetModelHandle(),bound,open); ui.update();
            check(top()==howto,"How to play opens above the focused menu");
            auto closed=bound; closed.howtoOpen=false;
            aiverse::client::syncUiState(c.GetModelHandle(),bound,closed);
            menu->Close(); howto->Close(); ui.update();
        }
    }
    check(testScreenReader(ui)==0,"screen reader");
    {   // the main button of the front document, pressed by a gamepad: hidden and disabled ones are passed over
        struct Clicks final : Rml::EventListener { std::string last; void ProcessEvent(Rml::Event& e) override { last=e.GetCurrentElement()->GetId(); } } clicks;
        auto* page=ui.context()->LoadDocumentFromMemory("<rml><head><style>body{width:100px;height:100px;} button{display:block;width:90px;height:20px;} .off{display:none;} .dead{pointer-events:none;}</style></head><body>"
            "<div class=\"off\"><button id=\"a\" pad-default=\"\">a</button></div><button id=\"b\" class=\"dead\" pad-default=\"\">b</button><button id=\"c\" pad-default=\"\">c</button></body></rml>");
        check(page!=nullptr,"pad document");
        if(page) {
            page->Show(); page->PullToFront(); ui.update();
            for(const char* id:{"a","b","c"}) page->GetElementById(id)->AddEventListener(Rml::EventId::Click,&clicks);
            check(ui.pressDefault()&&clicks.last=="c","the visible default button is pressed");
            for(const char* id:{"a","b","c"}) page->GetElementById(id)->RemoveEventListener(Rml::EventId::Click,&clicks);
            page->Close(); ui.update();
        }
    }
    ui.setViewport(800,600,1); ui.update();
    {   // a gamepad goes through the buttons of a page; a window over it keeps the choice to itself
        struct Clicks final : Rml::EventListener { std::string last; void ProcessEvent(Rml::Event& e) override { last=e.GetCurrentElement()->GetId(); } } clicks;
        auto* page=ui.context()->LoadDocumentFromMemory(R"rml(<rml><head><style>body { width: 800px; height: 600px; }
            button, div { display: block; position: absolute; pointer-events: auto; } button { width: 100px; height: 40px; }
            #a { left: 10px; top: 10px; } #b { left: 200px; top: 10px; } #c { left: 10px; top: 100px; width: 290px; } #far { left: 10px; top: 300px; }
            #window { left: 0; top: 0; width: 800px; height: 600px; display: none; } #ok { left: 300px; top: 200px; }
            #list { left: 400px; top: 300px; width: 120px; height: 60px; overflow: hidden auto; } #list button { position: relative; } </style></head>
            <body><button id="a">a</button><button id="b" pad-default="">b</button><button id="c">c</button><button id="far">f</button>
            <div id="list"><button id="l1">1</button><button id="l2">2</button><button id="l3">3</button></div>
            <div id="window"><button id="ok" pad-back="">ok</button></div></body></rml>)rml","pad page");
        check(page!=nullptr,"pad page");
        page->Show(); page->PullToFront(); ui.update();
        const char* ids[]={"a","b","c","far","l1","l2","l3","ok"};
        for(const char* id:ids) page->GetElementById(id)->AddEventListener(Rml::EventId::Click,&clicks);
        auto pressed=[&]{ clicks.last.clear(); ui.padShow(true); ui.update(); ui.padPress(); return clicks.last; };
        check(pressed()=="b","the choice starts at the main button");
        ui.padMove(-1,0); check(pressed()=="a","left");
        ui.padMove(0,1); check(pressed()=="c","down to the wide button");
        ui.padMove(0,1); check(pressed()=="far","down again");
        ui.padMove(1,0); check(pressed()=="l1","right into the list");
        ui.padMove(0,1); ui.update(); ui.padMove(0,1); ui.update(); check(pressed()=="l3","down the list, to a button it had not shown");
        check(page->GetElementById("list")->GetScrollTop()>0,"the list has scrolled to it");
        check(!ui.padBack(),"nothing to go back from");
        page->GetElementById("window")->SetProperty("display","block"); ui.update();
        check(pressed()=="ok","a window takes the choice");
        ui.padMove(-1,0); check(pressed()=="ok","and keeps it");
        clicks.last.clear(); check(ui.padBack()&&clicks.last=="ok","the way back");
        page->GetElementById("window")->SetProperty("display","none"); ui.update();
        check(pressed()=="b","closed: the main button again");
        ui.padShow(false); ui.update();
        Rml::ElementList rings; page->QuerySelectorAll(rings,".pad-ring"); check(rings.empty(),"no ring without a pad");
        for(const char* id:ids) page->GetElementById(id)->RemoveEventListener(Rml::EventId::Click,&clicks);
        page->Close(); ui.update();
    }
    check(testTouchScroll(ui)==0,"touch scrolling");
    {   // The on-screen keyboard follows the focused field, and a tap on that field brings back one that is not there.
        using namespace aiverse;
        using E = platform::EventType;
        auto* page=ui.context()->LoadDocumentFromMemory(R"rml(<rml><head><style>body { margin: 0; width: 100%; height: 100%; }
            input { display: block; position: absolute; left: 0; width: 200px; height: 40px; } #a { top: 0; } #b { top: 60px; }
            #plain { display: block; position: absolute; left: 0; top: 120px; width: 200px; height: 40px; tab-index: auto; }</style></head>
            <body><input id="a" type="text"/><input id="b" type="text"/><div id="plain"/></body></rml>)rml","typing");
        check(page,"page with text fields");
        page->Show(); ui.update();
        auto tap=[&](float x,float y) {
            for(E type : {E::TouchBegin,E::TouchEnd}) { platform::Event e; e.type=type; e.x=x; e.y=y; e.touchId=3; ui.handleEvent(e); }
            const int asked=platform::keyboardAsked; platform::keyboardAsked=0; return asked;
        };
        platform::keyboardAsked=platform::keyboardLeft=0; platform::typing=false; platform::keyboardHeight=0;
        page->GetElementById("a")->Focus(); ui.update();
        check(platform::keyboardAsked==1 && platform::typing,"a field a script focuses asks for the keyboard, without a tap");
        ui.update();
        check(platform::keyboardAsked==1,"and asks once, not in every frame");
        platform::keyboardAsked=0;
        check(tap(50,20)==1,"a tap on the focused field asks again: no keyboard has come");
        platform::keyboardHeight=300;
        check(tap(50,20)==0,"it is there: nothing to ask for");
        check(tap(50,80)==1,"another field takes it over");
        platform::keyboardHeight=0;                      // put away, and the field has kept its focus
        check(tap(50,80)==1,"put away, a tap brings it back");
        platform::Event cancel; cancel.type=E::TouchBegin; cancel.x=50; cancel.y=80; cancel.touchId=3; ui.handleEvent(cancel);
        cancel.type=E::TouchCancel; ui.handleEvent(cancel);
        check(platform::keyboardAsked==0,"a finger the system takes away is no tap");
        check(tap(50,140)==0 && platform::keyboardLeft==1 && !platform::typing,"a tap beside the fields lets the keyboard go");
        page->GetElementById("a")->Focus(); ui.update();
        platform::Event ended; ended.type=E::TextInputEnded; platform::typing=false; ui.handleEvent(ended); ui.update();
        platform::keyboardAsked=0;
        check(!ui.textInputFocused() && !platform::typing,"closed by the player the field lets go");
        check(tap(50,20)>=1 && platform::typing,"and the next tap opens it");
        page->GetElementById("a")->Blur(); ui.update();
        page->Close(); ui.update();
        platform::typing=false; platform::keyboardAsked=0;
    }
    {   // The RmlUi debugger exists only after F8: its hidden documents would be updated every frame.
        auto debugDocuments=[&]{
            int n=0; auto* root=ui.context()->GetRootElement();
            for(int i=0;i<root->GetNumChildren();++i) n+=root->GetChild(i)->GetId().rfind("rmlui-debug",0)==0;
            return n;
        };
        check(debugDocuments()==0,"no debugger documents before the first toggle");
        using namespace aiverse;
        using K = platform::Key;
        using E = platform::EventType;
        client::UiDebuggerInput shortcut;
        auto send = [&](E type, K key = K::Unknown, bool allowed = true, bool repeat = false) {
            platform::Event event;
            event.type = type; event.key = key; event.repeat = repeat;
            const bool captured = ui.handleEvent(event);
            const auto result = shortcut.route(event, allowed && !captured && !ui.textInputFocused());
            if (result.toggle) ui.toggleDebugger();
            return result;
        };
        check(!send(E::KeyDown, K::F8, false).toggle, "captured keyboard cannot open debugger");
        send(E::KeyUp, K::F8);
        send(E::FocusLost);
        check(!send(E::KeyDown, K::F8).toggle, "unfocused shortcut ignored");
        send(E::FocusGained);
        check(!send(E::KeyDown, K::F8, true, true).toggle && !debugDocuments(), "no repeat after blur");

        // A foreign plugin forces Initialise to fail. Do not change its visibility or
        // advance the local toggle state. After the plugin leaves, the first press opens.
        check(Rml::Debugger::Initialise(ui.context()), "foreign debugger setup");
        Rml::Debugger::SetVisible(false);
        ui.toggleDebugger(); ui.update();
        check(!Rml::Debugger::IsVisible(), "initialisation failure leaves foreign debugger hidden");
        Rml::Debugger::Shutdown(); ui.update();
        check(!debugDocuments(), "foreign debugger released");
        auto down = send(E::KeyDown, K::F8);
        ui.update(); ui.render();
        check(down.toggle && down.consumed && debugDocuments()>0 && Rml::Debugger::IsVisible(), "F8 creates debugger after failure");
        auto repeated = send(E::KeyDown, K::F8, true, true);
        check(!repeated.toggle && repeated.consumed && !send(E::KeyDown, K::F8).toggle, "held key toggles once");
        check(send(E::KeyUp, K::F8).consumed, "debugger owns key release");
        check(shortcut.system().rebind(shortcut.context, shortcut.mapping,
              {lib::gameplay::inputflow::Device::Keyboard, int(K::F7)}), "remap debugger");
        check(!send(E::KeyDown, K::F8).consumed, "original F8 no longer bound");
        send(E::KeyUp, K::F8);
        check(send(E::KeyDown, K::F7).toggle, "rebound key toggles");
        ui.update();
        check(!Rml::Debugger::IsVisible() && debugDocuments()>0, "hidden debugger stays allocated");
        send(E::FocusLost); send(E::FocusGained);
        check(send(E::KeyDown, K::F7).toggle, "focus loss releases held shortcut");
        ui.update();
        check(Rml::Debugger::IsVisible(), "owner debugger visible");
    }
    {   // the pictures of pages: over the limit those go that nobody has seen for the longest time, and a page opened again has its own
        std::vector<std::string> readNow;
        ui.setImageSource([&](const std::string& path, int& w, int& h, std::vector<unsigned char>& rgba) {
            if (path.rfind("ui/page", 0) != 0) return false;
            readNow.push_back(path); w = h = 256; rgba.assign(size_t(w) * size_t(h) * 4, 200);
            return true;
        });
        const size_t one = 256 * 256 * 4, before = ui.pictureBytes();
        std::vector<Rml::ElementDocument*> pages;
        for (const char* n : {"1", "2", "3"}) {
            files["ui/page" + std::string(n) + ".rml"] = "<rml><head><style>body { width: 300px; height: 300px; } img { display: block; width: 256px; height: 256px; }"
                "</style></head><body><img src=\"page" + std::string(n) + ".pic\"/></body></rml>";
            pages.push_back(ui.loadDocument("page" + std::string(n) + ".rml"));
            check(pages.back(), "page with a picture"); if (!pages.back()) return 1;
        }
        const auto show = [&](int page, int frames) {
            for (int i = 0; i < 3; ++i) { if (i == page) pages[size_t(i)]->Show(); else pages[size_t(i)]->Hide(); }
            for (int i = 0; i < frames; ++i) { ui.update(); ui.render(); }
        };
        show(0, 700); show(1, 700); show(2, 700);
        check(ui.pictureBytes() == before + 3 * one && readNow.size() == 3, "without a limit every picture stays");
        ui.setPictureMemory(before + 2 * one);
        show(2, 60);
        check(ui.pictureBytes() == before + 2 * one, "over the limit one goes");
        readNow.clear(); show(1, 5);
        check(readNow.empty(), "it was not the one seen later");
        show(0, 5);
        check(readNow.size() == 1 && readNow[0].find("page1.pic") != std::string::npos, "the longest unseen has gone and is read again");
        ui.setPictureMemory(1); show(0, 700);
        check(ui.pictureBytes() == one, "what is on the screen stays whatever the limit");
        ui.setPictureMemory(0); ui.setImageSource({});
        for (auto* p : pages) p->Close();
        ui.update();
    }
    // X6c: further layers (several in-world panels): own context, size, documents and input on the first layer's RmlUi.
    {
        aiverse::ui::UiLayer panel;
        check(panel.init(dev,nullptr,read),"second layer");
        check(panel.context() && panel.context()!=ui.context(),"second layer has its own context");
        ui.toggleDebugger(); ui.update();
        panel.toggleDebugger(); ui.update();
        check(!Rml::Debugger::IsVisible(), "secondary layer cannot open owner debugger");
        ui.toggleDebugger(); ui.update();
        panel.toggleDebugger(); ui.update();
        check(Rml::Debugger::IsVisible(), "secondary layer cannot hide owner debugger");
        ui.toggleDebugger(); ui.update();
        auto pm=panel.context()->CreateDataModel("game");
        int panelClicks=0;
        pm.BindEventCallback("act",[&](Rml::DataModelHandle,Rml::Event&,const Rml::VariantList&){++panelClicks;});
        auto* pdoc=panel.loadDocument("hud.rml");
        check(pdoc && pdoc->GetElementById("action"),"second layer loads documents through the shared files");
        panel.setViewport(512,256,1); panel.update();
        check(panel.context()->GetDimensions()==Rml::Vector2i(512,256) && ui.context()->GetDimensions()==Rml::Vector2i(800,600),"layers keep their own sizes");
        const int before=clicks;
        panel.context()->ProcessMouseMove(20,20,0); panel.context()->ProcessMouseButtonDown(0,0); panel.context()->ProcessMouseButtonUp(0,0);
        check(panelClicks==1 && clicks==before,"input goes to the layer it is given to");
        panel.render(); check(dev.viewport.w==512 && dev.viewport.h==256,"second layer renders at its size");
        ui.update(); ui.render(); check(dev.viewport.w==800 && dev.viewport.h==600,"first layer still renders");
        aiverse::ui::UiLayer third;
        check(third.init(dev,nullptr,read) && third.context()!=panel.context(),"third layer");
        third.shutdown();
        ui.update(); ui.render(); panel.update(); panel.render();
        check(dev.viewport.w==512 && dev.viewport.h==256, "remaining panel renders after another closes");
        check(panel.context() && panel.context()->GetNumDocuments()>=1,"shutting a further layer down leaves the others");
        // The first layer shuts RmlUi down: a further layer still alive becomes inert, and its shutdown is safe.
        aiverse::ui::UiLayer late;
        check(late.init(dev,nullptr,read),"late layer");
        ui.shutdown();
        check(!late.context() && !panel.context(),"further layers are inert after the first layer's shutdown");
        late.update(); late.render(); late.shutdown(); panel.shutdown();
        check(dev.alive==0,"UI texture cleanup with several layers");
        check(ui.init(dev,nullptr,read),"first layer again after several layers");
    }
    ui.shutdown(); check(dev.alive==0,"UI texture cleanup");
    check(ui.init(dev,nullptr,read),"reinitialize for another play session");
    ui.shutdown(); check(dev.alive==0,"second session texture cleanup");
    std::printf("embedded UI: %d failures\n",errors); return errors?1:0;
}
