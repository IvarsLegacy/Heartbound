-- Skyrim 1.7 beta of HerzensbandCore (public, without the private part): the same sources against alandtse's
-- CommonLibSSE-NG 22.x (knows 1.7.104 and the format-5 Address Library). Used by tools/build17.ps1.
set_xmakever('3.0.1')
includes(os.getenv('COMMONLIB_PATH'))

set_project('HerzensbandCore')
set_version('1.4.1')
set_languages('c++23')
set_toolset('msvc', 'ninja')
add_rules('mode.release')

target('HerzensbandCore')
    add_deps('commonlibsse-ng')
    set_symbols('debug')
    add_rules('commonlibsse-ng.plugin', {
        name        = 'HerzensbandCore',
        author      = 'LencevioX',
        description = 'Heartbound: relationships for OStim Standalone.'
    })
    local root = os.getenv('HB_ROOT')
    for _, f in ipairs({'Main', 'Model', 'UI', 'AI', 'Test', 'Special', 'Bond', 'Scenes', 'Presence', 'Life', 'Legende', 'Friend', 'Lang', 'Overlay', 'Awww', 'Compat', 'Banter'}) do
        add_files(root .. '/native/src/' .. f .. '.cpp')
    end
    add_includedirs(root .. '/native/src')
    add_forceincludes(root .. '/native/build17/fmt_compat.h')
    add_cxxflags('/EHsc', '/utf-8', '/permissive-', '/Zc:preprocessor', '/wd4100', '/wd4189', {force = true})
    add_defines('HB_BUILD17', 'HB_PUBLIC=1', 'WIN32_LEAN_AND_MEAN', 'NOMINMAX', 'UNICODE', '_UNICODE')
    add_syslinks('advapi32', 'bcrypt', 'd3d11', 'dxgi', 'ole32', 'version', 'user32')
