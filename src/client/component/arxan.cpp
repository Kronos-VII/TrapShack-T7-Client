#include <std_include.hpp>

#include "scheduler.hpp"
#include <loader/component_loader.hpp>

#include <steam/steam.hpp>

#include <utils/flags.hpp>
#include <utils/hook.hpp>
#include <utils/pe.hpp>
#include <utils/signature.hpp>
#include <utils/string.hpp>

#include <stack>

#define ProcessDebugPort 7
#define ProcessDebugObjectHandle 30
#define ProcessDebugFlags 31
#define ProcessImageFileNameWin32 43

namespace arxan {
namespace detail {
void *callstack_proxy_addr{nullptr};
static thread_local const void *address_to_call{};

void set_address_to_call(const void *address) { address_to_call = address; }
} // namespace detail

namespace {
thread_local std::stack<uint64_t> address_stack{};

const void *get_address_to_call() { return detail::address_to_call; }

void store_address(const uint64_t address) { address_stack.push(address); }

uint64_t get_stored_address() {
  const unsigned long long res = address_stack.top();
  address_stack.pop();

  return res;
}

void callstack_return_stub(utils::hook::assembler &a) {
  a.get().push(rax);
  a.pushad64();

  a.call_aligned(get_stored_address);
  a.get().mov(qword_ptr(rsp, 0x80), rax);

  a.popad64();

  a.get().add(rsp, 8);

  a.jmp(qword_ptr(rsp, -8));
}

uint64_t get_callstack_return_stub() {
  /*
     Note: in case of future client or dedicated server updates, this address
     corresponds to the first series of 13 `0xCC` (`int 3`) unused alignment
     padding bytes in the module, displaced by +2.
  */
  static const uintptr_t placeholder = 0x141DC7FD4_g;
  utils::hook::set<uint8_t>(placeholder - 2, 0xFF); // fakes a call
  utils::hook::nop(placeholder, 1);
  utils::hook::jump(placeholder + 1,
                    utils::hook::assemble(callstack_return_stub));

  return placeholder;
}

void callstack_stub(utils::hook::assembler &a) {
  a.get().push(rax);

  a.pushad64();
  a.call_aligned(get_address_to_call);
  a.get().mov(qword_ptr(rsp, 0x80), rax);

  a.get().mov(rcx, qword_ptr(rsp, 0x88));
  a.call_aligned(store_address);

  a.get().mov(rax, get_callstack_return_stub());
  a.get().mov(qword_ptr(rsp, 0x88), rax);

  a.popad64();

  a.get().add(rsp, 8);

  a.jmp(qword_ptr(rsp, -8));
}

constexpr uint64_t PSEUDO_STEAM_ID = 0x1337;
const HANDLE pseudo_steam_handle = reinterpret_cast<HANDLE>(
    reinterpret_cast<uint64_t>(INVALID_HANDLE_VALUE) - PSEUDO_STEAM_ID);

utils::hook::detour nt_close_hook;
utils::hook::detour nt_query_system_information_hook;
utils::hook::detour nt_query_information_process_hook;
utils::hook::detour create_mutex_ex_a_hook;
utils::hook::detour open_process_hook;
utils::hook::detour create_thread_hook;

void *original_first_tls_callback = nullptr;

void **get_tls_callbacks() {
  const utils::nt::library game{};
  const IMAGE_DATA_DIRECTORY &entry =
      game.get_optional_header()->DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS];
  if (entry.VirtualAddress == 0u || entry.Size == 0u) {
    return nullptr;
  }

  const IMAGE_TLS_DIRECTORY *tls_dir = reinterpret_cast<IMAGE_TLS_DIRECTORY *>(
      game.get_ptr() + entry.VirtualAddress);
  return reinterpret_cast<void **>(tls_dir->AddressOfCallBacks);
}

void disable_tls_callbacks() {
  void **tls_callbacks = get_tls_callbacks();
  if (tls_callbacks != nullptr) {
    original_first_tls_callback = *tls_callbacks;
    utils::hook::set(reinterpret_cast<void *>(tls_callbacks), nullptr);
  }
}

void restore_tls_callbacks() {
  void **tls_callbacks = get_tls_callbacks();
  if (tls_callbacks != nullptr) {
    utils::hook::set(reinterpret_cast<void *>(tls_callbacks),
                     original_first_tls_callback);
  }
}

HANDLE WINAPI create_thread_stub(const LPSECURITY_ATTRIBUTES thread_attributes,
                                 const SIZE_T stack_size,
                                 const LPTHREAD_START_ROUTINE start_address,
                                 const LPVOID parameter,
                                 const DWORD creation_flags,
                                 const LPDWORD thread_id) {
  if (utils::nt::library::get_by_address(start_address) ==
      utils::nt::library{}) {
    restore_tls_callbacks();

    create_thread_hook.clear();
    return CreateThread(thread_attributes, stack_size, start_address, parameter,
                        creation_flags, thread_id);
  }

  return create_thread_hook.invoke<HANDLE>(thread_attributes, stack_size,
                                           start_address, parameter,
                                           creation_flags, thread_id);
}

HANDLE process_id_to_handle(const DWORD pid) {
  return reinterpret_cast<HANDLE>(static_cast<DWORD64>(pid));
}

HANDLE WINAPI open_process_stub(const DWORD access, const BOOL inherit,
                                const DWORD pid) {
  if (pid == PSEUDO_STEAM_ID) {
    return pseudo_steam_handle;
  }

  return open_process_hook.invoke<HANDLE>(access, inherit, pid);
}

HANDLE create_mutex_ex_a_stub(const LPSECURITY_ATTRIBUTES attributes,
                              const LPCSTR name, const DWORD flags,
                              const DWORD access) {
  if (name == "$ IDA trusted_idbs"s || name == "$ IDA registry mutex $"s) {
    return nullptr;
  }

  return create_mutex_ex_a_hook.invoke<HANDLE>(attributes, name, flags, access);
}

bool remove_evil_keywords_from_string(const UNICODE_STRING &string) {
  static const std::wstring evil_keywords[] = {
      L"IDA",          L"ida",    L"HxD",    L"cheatengine",
      L"Cheat Engine", L"x96dbg", L"x32dbg", L"x64dbg",
      L"Wireshark",    L"Debug",  L"DEBUG",  L"msvsmon",
  };

  if (string.Buffer == nullptr || string.Length == 0u) {
    return false;
  }

  const std::wstring_view path(string.Buffer,
                               string.Length / sizeof(string.Buffer[0]));

  bool modified = false;
  for (const std::wstring &keyword : evil_keywords) {
    while (true) {
      const size_t pos = path.find(keyword);
      if (pos == std::wstring::npos) {
        break;
      }

      modified = true;

      for (size_t i = 0; i < keyword.size(); ++i) {
        string.Buffer[pos + i] = L'a';
      }
    }
  }

  return modified;
}

bool remove_evil_keywords_from_string(wchar_t *str, const size_t length) {
  UNICODE_STRING unicode_string{};
  unicode_string.Buffer = str;
  unicode_string.Length = static_cast<uint16_t>(length);
  unicode_string.MaximumLength = unicode_string.Length;

  return remove_evil_keywords_from_string(unicode_string);
}

int WINAPI get_window_text_a_stub(const HWND wnd, const LPSTR str,
                                  const int max_count) {
  std::wstring wstr{};
  wstr.resize(max_count);

  const int res = GetWindowTextW(wnd, wstr.data(), max_count);
  if (res != 0) {
    remove_evil_keywords_from_string(wstr.data(), res);

    const std::string regular_str(wstr.begin(), wstr.end());
    memset(str, 0, max_count);
    memcpy(str, regular_str.data(), res);
  }

  return res;
}

NTSTATUS NTAPI nt_query_system_information_stub(
    const SYSTEM_INFORMATION_CLASS system_information_class,
    const PVOID system_information, const ULONG system_information_length,
    const PULONG return_length) {
  const long status = nt_query_system_information_hook.invoke<NTSTATUS>(
      system_information_class, system_information, system_information_length,
      return_length);

  if (NT_SUCCESS(status)) {
    if (system_information_class == SystemProcessInformation &&
        !utils::nt::is_shutdown_in_progress()) {
      bool injected_steam = false;
      uint8_t *addr = static_cast<uint8_t *>(system_information);
      while (true) {
        SYSTEM_PROCESS_INFORMATION *info =
            reinterpret_cast<SYSTEM_PROCESS_INFORMATION *>(addr);
        remove_evil_keywords_from_string(info->ImageName);

        static const HANDLE our_pid =
            process_id_to_handle(GetCurrentProcessId());

        if (!injected_steam && info->UniqueProcessId != our_pid) {
          static wchar_t steam_path[] = L"steam.exe";

          info->UniqueProcessId = process_id_to_handle(PSEUDO_STEAM_ID);
          info->ImageName.Buffer = steam_path;
          info->ImageName.Length =
              static_cast<uint16_t>(wcslen(steam_path) * 2u);
          info->ImageName.MaximumLength = info->ImageName.Length;

          injected_steam = true;
        }

        if (info->NextEntryOffset == 0u) {
          break;
        }

        addr = addr + info->NextEntryOffset;
      }
    }
  }

  return status;
}

bool handle_pseudo_steam_process(const HANDLE handle,
                                 const PROCESSINFOCLASS info_class,
                                 const PVOID info, const ULONG info_length,
                                 const PULONG ret_length, NTSTATUS *status) {
  if (handle != pseudo_steam_handle || static_cast<int>(info_class) != 43) {
    return false;
  }

  const char *steam_folder = steam::SteamAPI_GetSteamInstallPath();
  const std::string steam_path = steam_folder + "\\steam.exe"s;
  const std::wstring wide_path(steam_path.begin(), steam_path.end());

  const ULONG required_size = static_cast<ULONG>(
      ((wide_path.size() + 1u) * 2u) + sizeof(UNICODE_STRING));

  if (ret_length != nullptr) {
    *ret_length = required_size;
  }

  if (info_length < required_size) {
    *status = static_cast<LONG>(0xC0000004);
    return true;
  }

  memset(info, 0, info_length);

  UNICODE_STRING &str = *static_cast<UNICODE_STRING *>(info);
  str.Buffer = reinterpret_cast<wchar_t *>(&str + 1);
  str.Length = static_cast<uint16_t>(wide_path.size() * 2u);
  str.MaximumLength = str.Length;

  memcpy(str.Buffer, wide_path.data(), str.Length);

  *status = 0;
  return true;
}

NTSTATUS WINAPI nt_query_information_process_stub(
    const HANDLE handle, const PROCESSINFOCLASS info_class, const PVOID info,
    const ULONG info_length, const PULONG ret_length) {
  NTSTATUS status{0};
  if (handle_pseudo_steam_process(handle, info_class, info, info_length,
                                  ret_length, &status)) {
    return status;
  }

  status = nt_query_information_process_hook.invoke<NTSTATUS>(
      handle, info_class, info, info_length, ret_length);

  if (NT_SUCCESS(status)) {
    if (info_class == ProcessBasicInformation) {
      static_cast<PPROCESS_BASIC_INFORMATION>(info)->Reserved3 =
          process_id_to_handle(PSEUDO_STEAM_ID);
    } else if (info_class == ProcessDebugObjectHandle) {
      *static_cast<HANDLE *>(info) = nullptr;
      return static_cast<LONG>(0xC0000353);
    } else if (info_class == ProcessImageFileName ||
               static_cast<int>(info_class) == ProcessImageFileNameWin32) {
      remove_evil_keywords_from_string(*static_cast<UNICODE_STRING *>(info));
    } else if (info_class == ProcessDebugPort) {
      *static_cast<HANDLE *>(info) = nullptr;
    } else if (info_class == ProcessDebugFlags) {
      *static_cast<ULONG *>(info) = 1;
    }
  }

  return status;
}

NTSTATUS NTAPI nt_close_stub(const HANDLE handle) {
  if (handle == pseudo_steam_handle) {
    return 0;
  }

  char info[16];
  if (NtQueryObject(handle, static_cast<OBJECT_INFORMATION_CLASS>(4), &info, 2,
                    nullptr) >= 0 &&
      reinterpret_cast<size_t>(handle) != 0x12345) {
    return nt_close_hook.invoke<NTSTATUS>(handle);
  }

  return STATUS_INVALID_HANDLE;
}

void hide_being_debugged() {
  struct _PEB *const peb = reinterpret_cast<PPEB>(__readgsqword(0x60));
  peb->BeingDebugged = static_cast<BOOL>(false);
  *reinterpret_cast<PDWORD>(reinterpret_cast<LPSTR>(peb) + 0xBC) &= ~0x70;
}

void restore_debug_functions() {
  static const char *functions[] = {
      "DbgBreakPoint",
      "DbgUserBreakPoint",
      "DbgUiConnectToDbg",
      "DbgUiContinue",
      "DbgUiConvertStateChangeStructure",
      "DbgUiDebugActiveProcess",
      "DbgUiGetThreadDebugObject",
      "DbgUiIssueRemoteBreakin",
      "DbgUiRemoteBreakin",
      "DbgUiSetThreadDebugObject",
      "DbgUiStopDebugging",
      "DbgUiWaitStateChange",
      "DbgPrintReturnControlC",
      "DbgPrompt",
  };

  using buffer = uint8_t[15];
  static buffer buffers[std::size(functions)] = {};
  static bool loaded = false;

  const utils::nt::library ntdll("ntdll.dll");

  for (uint8_t i = 0; i < static_cast<uint8_t>(std::size(functions)); ++i) {
    void *func = ntdll.get_proc<void *>(functions[i]);
    if (func != nullptr) {
      if (!loaded) {
        memcpy(buffers[i], func, sizeof(buffer));
      } else {
        utils::hook::copy(func, buffers[i], sizeof(buffer));
      }
    }
  }

  loaded = true;
}

void patch_checksum_comparisons_new() {
  // Variant 1: XOR table equality check
  constexpr uint8_t XOR_EQUALITY_CHECK_PATCH[] = {0x48, 0x31, 0xC9,
                                                  0x90, 0x90, 0x90};
  for (uint8_t *i : "8B 0C 8B 33 0C 82"_sig) {
    utils::hook::set<uint8_t, std::size(XOR_EQUALITY_CHECK_PATCH)>(
        i, XOR_EQUALITY_CHECK_PATCH);
  }

  // Variant 2: Subtraction equality check
  constexpr uint8_t SUB_EQUALITY_CHECK_PATCH[] = {0x48, 0x31, 0xC9, 0x90,
                                                  0x90, 0x90, 0x90, 0x90};
  for (uint8_t *i : "8B 0C 8B F7 D9 03 0C 82"_sig) {
    utils::hook::set<uint8_t, std::size(SUB_EQUALITY_CHECK_PATCH)>(
        i, SUB_EQUALITY_CHECK_PATCH);
  }

  // Variant 3: Direct table comparison
  constexpr uint8_t LUT_EQUALITY_CHECK_PATCH[] = {0x48, 0x31, 0xC0,
                                                  0x48, 0x31, 0xD2};
  for (uint8_t *i : "8B 04 82 8B 14 8B 3B C2"_sig) {
    utils::hook::set<uint8_t, std::size(LUT_EQUALITY_CHECK_PATCH)>(
        i, LUT_EQUALITY_CHECK_PATCH);
  }
}

LONG WINAPI exception_filter(const LPEXCEPTION_POINTERS info) {
  if (info->ExceptionRecord->ExceptionCode == STATUS_INVALID_HANDLE) {
    return EXCEPTION_CONTINUE_EXECUTION;
  }

  return EXCEPTION_CONTINUE_SEARCH;
}
} // namespace

int WINAPI get_system_metrics_stub(const int index) {
  if (SM_REMOTESESSION == index) {
    return 0;
  }

  return GetSystemMetrics(index);
}

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("arxan");

  void post_load() override {

    if (utils::flags::has_flag("dump")) {
      const char *output_file_name = "BlackOps3.dump.post_load.exe";
      std::filesystem::path output_file_path =
          game::get_game_path() / output_file_name;
      const bool successful = utils::pe::dump_loaded_pe(output_file_path);
      const char *base_file_name = "BlackOps3.exe";
      if (successful) {
        printf("%s dumped to %s successfully\n", base_file_name,
               output_file_path.string().c_str());
      } else {
        printf("Failed to dump %s to %s\n", base_file_name,
               output_file_path.string().c_str());
      }
    }

    WORD *dll_characteristics =
        &utils::nt::library().get_optional_header()->DllCharacteristics;
    utils::hook::set<WORD>(dll_characteristics,
                           *dll_characteristics |
                               IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE);

    disable_tls_callbacks();
    restore_debug_functions();

    hide_being_debugged();
    scheduler::loop(hide_being_debugged, scheduler::pipeline::async);

    create_thread_hook.create(CreateThread, create_thread_stub);

    create_mutex_ex_a_hook.create(CreateMutexExA, create_mutex_ex_a_stub);

    const utils::nt::library ntdll("ntdll.dll");
    nt_close_hook.create(ntdll.get_proc<void *>("NtClose"), nt_close_stub);

    void *nt_query_information_process =
        ntdll.get_proc<void *>("NtQueryInformationProcess");
    nt_query_information_process_hook.create(nt_query_information_process,
                                             nt_query_information_process_stub);

    void *nt_query_system_information =
        ntdll.get_proc<void *>("NtQuerySystemInformation");
    nt_query_system_information_hook.create(nt_query_system_information,
                                            nt_query_system_information_stub);
    nt_query_system_information_hook.move();

    open_process_hook.create(OpenProcess, open_process_stub);

#ifndef NDEBUG

#endif

    utils::hook::copy(this->window_text_buffer_, GetWindowTextA,
                      sizeof(this->window_text_buffer_));
    utils::hook::jump(GetWindowTextA, get_window_text_a_stub, true, true);
    utils::hook::move_hook(GetWindowTextA);

    AddVectoredExceptionHandler(1, exception_filter);

    void *sys_met_import =
        utils::nt::library{}.get_iat_entry("user32.dll", "GetSystemMetrics");
    if (sys_met_import != nullptr) {
      utils::hook::set(sys_met_import, get_system_metrics_stub);
    }
  }

  void post_unpack() override {

    patch_checksum_comparisons_new();

    // Server needs to be dumped here; arxan-packed if dumped prior.
    if (utils::flags::has_flag("dump")) {
      const char *output_file_name = "BlackOps3.dump.post_unpack.exe";
      std::filesystem::path output_file_path =
          game::get_game_path() / output_file_name;
      const bool successful = utils::pe::dump_loaded_pe(output_file_path);
      const char *base_file_name = "BlackOps3.exe";
      if (successful) {
        printf("%s dumped to %s successfully\n", base_file_name,
               output_file_path.string().c_str());
      } else {
        printf("Failed to dump %s to %s\n", base_file_name,
               output_file_path.string().c_str());
      }
    }

    detail::callstack_proxy_addr = utils::hook::assemble(callstack_stub);
  }

  [[nodiscard]] component_priority priority() const override {
    return component_priority::arxan;
  }

private:
  uint8_t window_text_buffer_[15]{};
};
} // namespace arxan

REGISTER_COMPONENT(arxan::component)
