// Herzensband - one face for two web-UI hosts: Magelight UI (preferred when installed) or Prisma UI.
// The pages are the same files (Data\PrismaUI\views\Herzensband\*.html); Magelight gets them by absolute path.
// Only UI.cpp includes this. The calls mirror the Prisma calls UI.cpp always made, so the menu code stays as it was.
#pragma once
#include "PrismaUI_API.h"
#include "MagelightUI_API.h"

#include <atomic>
#include <filesystem>
#include <string>

namespace HB::UI
{
	using View = std::uint64_t;
	using Listener = void (*)(const char*);
	enum class ViewKind { Menu, Prompt, Hud };

	class UiHost
	{
	public:
		// tries Magelight first, then Prisma; false when neither is installed
		bool Init(void (*onFocusLost)(View))
		{
			focusLost = onFocusLost;
			if (auto m = MAGELIGHT_API::RequestApi4(); m && m->hostVersionNumber >= kMinMagelight) {
				MAGELIGHT_API::ModDesc d{};
				d.size = sizeof(d);
				d.modId = "Heartbound";
				d.displayName = "Heartbound";
				d.modVersion = MAGELIGHT_API::PackVersion(1, 1, 0);
				d.minHostVersion = kMinMagelight;
				d.callbackThread = MAGELIGHT_API::CallbackThread::GameThread;
				d.onEvent = &UiHost::OnMagelightEvent;
				d.user = this;
				if (m->RegisterMod(&d, &mod) == MAGELIGHT_API::Result::Ok && mod) {
					ml = m;
					PagesDir();   // resolve once on this (game) thread
					spdlog::info("UI host: Magelight UI {}", m->hostVersion ? m->hostVersion : "?");
					return true;
				}
				spdlog::warn("UI host: Magelight UI refused the registration ({}) - trying Prisma UI", m->GetLastErrorMessage ? m->GetLastErrorMessage(mod) : "");
			} else if (m) {
				spdlog::warn("UI host: Magelight UI {} is older than 0.30.1 - trying Prisma UI", m->hostVersion ? m->hostVersion : "?");
			}
			pr = static_cast<PRISMA_UI_API::IVPrismaUI1*>(PRISMA_UI_API::RequestPluginAPI(PRISMA_UI_API::InterfaceVersion::V1));
			if (pr) spdlog::info("UI host: Prisma UI");
			return pr != nullptr;
		}

		bool IsMagelight() const { return ml != nullptr; }
		const char* Name() const { return ml ? "magelight" : (pr ? "prisma" : "none"); }
		// Magelight loads hidden pages in batches and delivers early calls after DOM ready: never wait for it
		bool ReadyOnCreate() const { return ml != nullptr; }

		View CreateView(const char* page, PRISMA_UI_API::OnDomReadyCallback onDomReady, ViewKind kind)
		{
			if (pr) return pr->CreateView(("Herzensband/" + std::string(page)).c_str(), onDomReady);
			if (!ml) return 0;
			const std::string path = (PagesDir() / page).string();
			MAGELIGHT_API::ViewDesc v{};
			v.size = sizeof(v);
			v.name = page;
			v.htmlPath = path.c_str();
			v.fullscreen = true;
			v.clickThrough = kind == ViewKind::Hud;
			v.startVisible = false;
			v.layer = kind == ViewKind::Hud ? MAGELIGHT_API::Layer::Hud : kind == ViewKind::Prompt ? MAGELIGHT_API::Layer::Popup : MAGELIGHT_API::Layer::Panel;
			v.onDomReady = onDomReady;
			MAGELIGHT_API::ViewId id = 0;
			const auto r = ml->CreateViewEx(mod, &v, &id);
			if (r != MAGELIGHT_API::Result::Ok) {
				spdlog::error("UI host: Magelight could not create {} ({}: {})", path, static_cast<int>(r), ml->GetLastErrorMessage(mod));
				return 0;
			}
			if (kind != ViewKind::Hud) ml->SetEscapeCapture(id, true);   // our pages answer Escape themselves (back / no)
			return id;
		}

		bool AnyFocus() const { return pr ? pr->HasAnyActiveFocus() : false; }
		bool HasFocus(View v) const { return pr ? pr->HasFocus(v) : true; }   // (1.4) Magelight reports a lost focus itself
		bool IsValid(View v) const { return pr ? pr->IsValid(v) : (ml && v && ml->IsViewValid(v)); }
		void Show(View v) const { if (pr) pr->Show(v); else if (ml) ml->ShowView(v, true); }
		void Hide(View v) const { if (pr) pr->Hide(v); else if (ml) ml->ShowView(v, false); }
		void Invoke(View v, const char* js) const { if (pr) pr->Invoke(v, js); else if (ml) ml->InvokeJS(v, js); }
		void SetOrder(View v, int order) const { if (pr) pr->SetOrder(v, order); }   // Magelight: the layer orders them

		void Focus(View v, bool pauseGame)
		{
			if (pr) { pr->Focus(v, pauseGame); return; }
			if (!ml) return;
			focused = v;
			const auto r = ml->RequestUIMode(v, pauseGame ? MAGELIGHT_API::kUIModeFlagPause : MAGELIGHT_API::kUIModeFlagNone);
			if (r != MAGELIGHT_API::Result::Ok) spdlog::warn("UI host: Magelight UI mode refused ({}: {})", static_cast<int>(r), ml->GetLastErrorMessage(mod));
		}
		void Unfocus(View v)
		{
			if (pr) { pr->Unfocus(v); return; }
			if (!ml || focused != v) return;   // Magelight releases per mod: never drop another view's focus
			focused = 0;
			ml->ReleaseUIMode(mod);
		}

		// Prisma calls listeners on its own thread; Magelight inline on its render thread, where SKSE's AddTask
		// must not be called - so the argument is copied and the handler runs as a Magelight game task
		void RegisterJSListener(View v, const char* name, Listener fn)
		{
			if (pr) { pr->RegisterJSListener(v, name, fn); return; }
			if (ml) ml->RegisterJSListenerEx(v, name, &UiHost::OnMagelightJs, reinterpret_cast<void*>(fn));
		}

	private:
		static constexpr std::uint32_t kMinMagelight = 3001;   // 0.30.1: PostGameTask (0.28.0: escape capture, v4: RegisterMod)
		PRISMA_UI_API::IVPrismaUI1* pr = nullptr;
		const MAGELIGHT_API::MagelightApi4* ml = nullptr;
		MAGELIGHT_API::ModId mod = 0;
		std::atomic<View> focused{ 0 };
		void (*focusLost)(View) = nullptr;

		static const std::filesystem::path& PagesDir()
		{
			static const std::filesystem::path dir = [] {
				wchar_t buf[MAX_PATH * 2]{};
				GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
				return std::filesystem::path(buf).parent_path() / L"Data" / L"PrismaUI" / L"views" / L"Herzensband";
			}();
			return dir;
		}

		struct Call { Listener fn; std::string arg; };
		static void OnMagelightJs(MAGELIGHT_API::ViewId, const char* arg, void* user)
		{
			auto* c = new Call{ reinterpret_cast<Listener>(user), arg ? arg : "" };
			auto* self = Instance();
			if (!self || !self->ml || self->ml->PostGameTask(&UiHost::RunCall, c) != MAGELIGHT_API::Result::Ok) delete c;
		}
		static void RunCall(void* user)
		{
			std::unique_ptr<Call> c(static_cast<Call*>(user));
			c->fn(c->arg.c_str());
		}
		static void OnMagelightEvent(const MAGELIGHT_API::EventData* ev, void* user)   // game thread
		{
			auto* self = static_cast<UiHost*>(user);
			if (!ev || !self) return;
			switch (ev->type) {
			case MAGELIGHT_API::Event::UIModeExited:
			case MAGELIGHT_API::Event::UIModeRefused:
				// Escape is ours, so this is a load, the host's toggle key or another mod taking over: close cleanly
				if (const View f = self->focused.exchange(0); f && self->focusLost) self->focusLost(f);
				break;
			case MAGELIGHT_API::Event::ViewLoadFailed:
				spdlog::error("UI host: page failed to load: {}", ev->detail ? ev->detail : "");
				break;
			case MAGELIGHT_API::Event::ConsoleMessage:
				if (ev->x >= 2) spdlog::warn("UI page error: {}", ev->detail ? ev->detail : "");
				break;
			case MAGELIGHT_API::Event::RenderDead:
				spdlog::error("UI host: Magelight UI turned itself off for this session");
				break;
			default: break;
			}
		}

	public:
		static UiHost*& Instance() { static UiHost* p = nullptr; return p; }
	};
}
