project('fcitx5-mikan', 'cpp', version : '2.0.0', license : 'MIT', default_options : ['c_std=c20', 'cpp_std=c++23'])
add_global_arguments('-Wno-non-virtual-dtor', language : 'cpp')
        
cpp = meson.get_compiler('cpp')

shared_module('mikan',
  files(
    'src/command.cpp',
    'src/context.cpp',
    'src/converter.cpp',
    'src/dictionary.cpp',
    'src/engine.cpp',
    'src/lib.cpp',
    'src/misc.cpp',
    'src/romaji-index.cpp',
    'src/romaji.cpp',
    'src/word.cpp',
  ),
  dependencies : [
    dependency('Fcitx5Core', version : ['>=5.1.11']),
    dependency('Fcitx5Utils'),
  ],
  name_prefix : '',
  install : true,
)

executable('mikan-dict-compile',
  files('src/dict-compile.cpp', 'src/dictionary.cpp'),
  install : true,
)

executable('mikan-ime-harness',
  files('tools/ime-harness.cpp', 'src/converter.cpp', 'src/dictionary.cpp', 'src/engine.cpp', 'src/misc.cpp', 'src/romaji.cpp', 'src/word.cpp'),
  dependencies : [
    dependency('Fcitx5Core', version : ['>=5.1.11']),
    dependency('Fcitx5Utils'),
  ],
)

test('converter', executable('converter-test',
  files('tests/converter-test.cpp', 'src/converter.cpp', 'src/dictionary.cpp', 'src/romaji.cpp'),
))

install_data('data/fcitx-mikan.conf', install_dir : get_option('datadir') / 'fcitx5/addon')
install_data('data/mikan.conf', install_dir : get_option('datadir') / 'fcitx5/inputmethod')
install_subdir('data/hicolor/', install_dir : get_option('datadir') / 'icons')
