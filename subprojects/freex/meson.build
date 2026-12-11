project(
    'freex',
    'cpp',
    version: '1.0.0',
    default_options: ['warning_level=3', 'werror=true', 'cpp_std=c++23'],
)

add_project_arguments('-DNOXX_TEST', language: 'cpp')
add_project_arguments(
    '-Wno-missing-designated-field-initializers',
    language: 'cpp',
)

inc = include_directories('src')

support_files = files('submodules/nolibc++/tests/noxx-support.cpp')

tests = {
    'proto': ['src/freex/crc.cpp', 'src/freex/proto.cpp'],
    'engine': ['src/freex/hid.cpp', 'src/freex/engine.cpp'],
    'lights': ['src/freex/lights.cpp'],
    'config': ['src/freex/crc.cpp', 'src/freex/blob.cpp', 'src/freex/store.cpp', 'src/freex/config.cpp'],
}

# config and lights write the blobs and the keycap light frames for the host tool checks below
dump_env = {'FREEX_DUMP_DIR': meson.current_build_dir()}
foreach name, sources : tests
    exe = executable(
        name + '-test',
        files('tests/' + name + '.cpp') + files(sources) + support_files,
        include_directories: inc,
        cpp_args: ['-fsanitize=undefined', '-fsanitize-trap=undefined'],
    )
    test(name, exe, env: dump_env, priority: 10)
endforeach

python = find_program('python3')
node = find_program('node')
test(
    'check-fxconfig',
    python,
    args: [files('tests/check_fxconfig.py'), meson.current_build_dir()],
    is_parallel: false,
)
test(
    'check-webui',
    node,
    args: [files('tests/check_webui.js'), meson.current_build_dir()],
    is_parallel: false,
)
