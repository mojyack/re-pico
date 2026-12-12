# host tests of the soc independent parts of src/ (meson setup build tests && meson test -C build)
project(
    're-pico-tests',
    'cpp',
    version: '1.0.0',
    default_options: ['warning_level=3', 'werror=true', 'cpp_std=c++23'],
)

add_project_arguments('-DNOXX_TEST', language: 'cpp')

# src/crypto and src/noxx include <noxx/...>
inc = include_directories('../src')

support_files = files('../submodules/nolibc++/tests/noxx-support.cpp')

tests = {
    'ble-sec': ['../src/ble/sec.cpp', '../src/crypto/aes.cpp', '../src/crypto/aes-cmac.cpp'],
}

foreach name, sources : tests
    exe = executable(
        name + '-test',
        files(name + '.cpp') + files(sources) + support_files,
        include_directories: inc,
        cpp_args: ['-fsanitize=undefined', '-fsanitize-trap=undefined'],
    )
    test(name, exe)
endforeach
