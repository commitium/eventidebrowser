# Eventide Browser graphical installer for Linux (GTK 3).
# Built by `./eventide installer`; see installer/linux/README.md.
project('eventide-installer', 'cpp',
  version: files('../../EVENTIDE_VERSION'),
  default_options: ['cpp_std=c++20', 'warning_level=3', 'buildtype=release',
                    'b_ndebug=if-release'],
  meson_version: '>=1.1')

gnome = import('gnome')
python = find_program('python3')

# Logo rendered from the single SVG source at build time.
logo = custom_target('logo',
  input: '../../branding/logo/eventide.svg',
  output: 'eventide-logo.png',
  command: [python, files('../../tools/branding.py'), 'render', '@OUTPUT@', '448'])

resources = gnome.compile_resources('installer-resources',
  'data/installer.gresource.xml',
  source_dir: ['data', meson.current_build_dir()],
  dependencies: [logo],
  c_name: 'installer')

executable('eventide-installer',
  'src/main.cc', resources,
  dependencies: [dependency('gtk+-3.0', version: '>=3.22')],
  cpp_args: ['-DEVENTIDE_VERSION="' + meson.project_version() + '"'],
  install: false)
