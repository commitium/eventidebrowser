// Eventide Browser installer for Linux.
//
// One binary, three modes:
//   eventide-installer                      graphical installer (GTK 3)
//   eventide-installer --unattended ...     command-line install; prints
//                                           "progress <0..1> <text>" lines
//   eventide-installer --screenshot=F ...   render a page to PNG (development)
//
// The GUI never copies files itself. It runs this binary in --unattended mode
// as a child process (through pkexec for a system-wide install) and follows
// its progress on stdout, so the privileged part is small and has no UI.
//
// Layout of the distribution directory next to this binary:
//   payload/eventide/           browser files (eventide, chrome-sandbox, ...)
//   payload/share/              desktop entry template, metainfo, icons

#include <gtk/gtk.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifndef EVENTIDE_VERSION
#define EVENTIDE_VERSION "0.0.0"
#endif

namespace fs = std::filesystem;

namespace {

constexpr char kAppId[] = "com.sololabs.Eventide";
constexpr char kLauncher[] = "eventide-browser";
constexpr char kMarker[] = ".eventide-install";
constexpr char kResources[] = "/com/sololabs/eventide/installer/";

// ---------------------------------------------------------------------------
// Install logic (no GTK widgets; shared by GUI child and CLI)

struct Paths {
  fs::path app;    // browser files
  fs::path bin;    // launcher symlink directory
  fs::path share;  // XDG data directory (applications, icons, metainfo)
};

// `root` prefixes every path; used by tests to install into a scratch tree.
Paths PathsFor(bool system, const fs::path& root) {
  auto in_root = [&](const fs::path& p) {
    return root.empty() ? p : root / p.relative_path();
  };
  if (system) {
    return {in_root("/opt/sololabs/eventide-browser"), in_root("/usr/local/bin"),
            in_root("/usr/local/share")};
  }
  const fs::path data = g_get_user_data_dir();  // usually ~/.local/share
  return {in_root(data / "sololabs" / "eventide-browser"),
          in_root(fs::path(g_get_home_dir()) / ".local" / "bin"), in_root(data)};
}

std::string ReadFile(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  if (!in) throw std::runtime_error("Cannot read " + p.string());
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

void WriteFile(const fs::path& p, const std::string& data, fs::perms perms) {
  fs::create_directories(p.parent_path());
  {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("Cannot write " + p.string());
    out << data;
  }
  fs::permissions(p, perms);
}

std::string ReplaceAll(std::string s, const std::string& from,
                       const std::string& to) {
  for (size_t pos = 0; (pos = s.find(from, pos)) != std::string::npos;
       pos += to.size()) {
    s.replace(pos, from.size(), to);
  }
  return s;
}

std::string DesktopExec(const fs::path& launcher) {
  std::string s = launcher.string();
  if (s.find_first_of(" \t\"") == std::string::npos) return s;
  return "\"" + ReplaceAll(ReplaceAll(s, "\\", "\\\\"), "\"", "\\\"") + "\"";
}

std::string DesktopEntry(const fs::path& payload, const fs::path& launcher) {
  const fs::path tmpl =
      payload / "share" / "applications" / (std::string(kAppId) + ".desktop.in");
  return ReplaceAll(ReadFile(tmpl), "@LAUNCHER@", DesktopExec(launcher));
}

void RunQuiet(std::vector<std::string> argv) {
  gchar* found = g_find_program_in_path(argv[0].c_str());
  if (!found) return;
  argv[0] = found;
  g_free(found);
  std::vector<char*> args;
  for (auto& a : argv) args.push_back(a.data());
  args.push_back(nullptr);
  g_spawn_sync(nullptr, args.data(), nullptr,
               static_cast<GSpawnFlags>(G_SPAWN_STDOUT_TO_DEV_NULL |
                                        G_SPAWN_STDERR_TO_DEV_NULL),
               nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
}

// Removes a previous installation at `paths`, but only one that this
// installer created (it carries the marker file listing its extra files).
void RemovePrevious(const Paths& paths) {
  if (!fs::exists(paths.app)) return;
  const fs::path marker = paths.app / kMarker;
  if (!fs::exists(marker)) {
    throw std::runtime_error(paths.app.string() +
                             " exists but was not created by this installer; "
                             "refusing to overwrite it.");
  }
  std::istringstream lines(ReadFile(marker));
  for (std::string line; std::getline(lines, line);) {
    if (line.empty() || line[0] == '#') continue;
    std::error_code ec;
    fs::remove(line, ec);
  }
  fs::remove_all(paths.app);
}

using ProgressFn = std::function<void(double, const std::string&)>;

struct InstallOptions {
  fs::path payload;
  bool system = false;
  bool menu = true;
  fs::path root;  // test prefix
};

void Install(const InstallOptions& opt, const ProgressFn& progress) {
  const fs::path src = opt.payload / "eventide";
  const fs::path share_src = opt.payload / "share";
  if (!fs::exists(src / "eventide") || !fs::exists(src / kLauncher)) {
    throw std::runtime_error("Installer payload is incomplete: " + src.string());
  }
  const Paths paths = PathsFor(opt.system, opt.root);

  progress(0.02, "Preparing");
  RemovePrevious(paths);

  // Copy browser files, reporting progress by bytes.
  uintmax_t total = 0, done = 0;
  for (const auto& e : fs::recursive_directory_iterator(src)) {
    if (e.is_regular_file() && !e.is_symlink()) total += e.file_size();
  }
  fs::create_directories(paths.app);
  double last_reported = 0;
  for (const auto& e : fs::recursive_directory_iterator(src)) {
    const fs::path dst = paths.app / fs::relative(e.path(), src);
    if (e.is_symlink()) {
      fs::copy_symlink(e.path(), dst);
    } else if (e.is_directory()) {
      fs::create_directories(dst);
    } else if (e.is_regular_file()) {
      fs::copy_file(e.path(), dst, fs::copy_options::overwrite_existing);
      fs::permissions(dst, e.status().permissions());
      done += e.file_size();
      const double f = total ? static_cast<double>(done) / total : 1.0;
      if (f - last_reported >= 0.01 || done == total) {
        last_reported = f;
        progress(0.05 + 0.80 * f, "Copying browser files");
      }
    }
  }

  std::vector<fs::path> extra;  // files outside paths.app, for uninstall

  progress(0.87, "Adding launcher");
  fs::create_directories(paths.bin);
  const fs::path link = paths.bin / kLauncher;
  if (fs::is_symlink(link)) fs::remove(link);
  if (fs::exists(link)) {
    throw std::runtime_error(link.string() + " already exists.");
  }
  // The symlink target is the real install location, without the test root.
  const fs::path real_app = PathsFor(opt.system, {}).app;
  fs::create_symlink(real_app / kLauncher, link);
  extra.push_back(link);

  progress(0.90, "Installing icons");
  const fs::path icons_src = share_src / "icons";
  if (fs::exists(icons_src)) {
    for (const auto& e : fs::recursive_directory_iterator(icons_src)) {
      if (!e.is_regular_file()) continue;
      const fs::path dst = paths.share / "icons" / fs::relative(e.path(), icons_src);
      fs::create_directories(dst.parent_path());
      fs::copy_file(e.path(), dst, fs::copy_options::overwrite_existing);
      extra.push_back(dst);
    }
  }
  const fs::path meta_src =
      share_src / "metainfo" / (std::string(kAppId) + ".metainfo.xml");
  if (fs::exists(meta_src)) {
    const fs::path dst = paths.share / "metainfo" / meta_src.filename();
    fs::create_directories(dst.parent_path());
    fs::copy_file(meta_src, dst, fs::copy_options::overwrite_existing);
    extra.push_back(dst);
  }

  if (opt.menu) {
    progress(0.93, "Adding to the application menu");
    const fs::path dst =
        paths.share / "applications" / (std::string(kAppId) + ".desktop");
    WriteFile(dst, DesktopEntry(opt.payload, PathsFor(opt.system, {}).bin / kLauncher),
              fs::perms::owner_read | fs::perms::owner_write |
                  fs::perms::group_read | fs::perms::others_read);
    extra.push_back(dst);
  }

  // The setuid helper is only needed where unprivileged user namespaces are
  // unavailable; it can only be set up by root.
  const fs::path sandbox = paths.app / "chrome-sandbox";
  if (opt.system && fs::exists(sandbox) && geteuid() == 0) {
    if (chown(sandbox.c_str(), 0, 0) != 0 || chmod(sandbox.c_str(), 04755) != 0) {
      throw std::runtime_error("Could not set up chrome-sandbox permissions.");
    }
  }

  progress(0.96, "Writing uninstaller");
  std::string marker = "# Eventide Browser " EVENTIDE_VERSION " install manifest\n"
                       "# scope: " + std::string(opt.system ? "system" : "user") + "\n";
  for (const auto& p : extra) marker += p.string() + "\n";
  WriteFile(paths.app / kMarker, marker,
            fs::perms::owner_read | fs::perms::owner_write |
                fs::perms::group_read | fs::perms::others_read);
  WriteFile(paths.app / "uninstall.sh",
            "#!/bin/sh\n"
            "# Removes Eventide Browser. Browsing data in ~/.config/eventide-browser"
            " is kept.\n"
            "set -e\n"
            "HERE=\"$(dirname \"$(readlink -f \"$0\")\")\"\n"
            "grep -v '^#' \"$HERE/" + std::string(kMarker) + "\" | while IFS= read -r f; do\n"
            "  [ -n \"$f\" ] && rm -f -- \"$f\"\n"
            "done\n"
            "DESKTOP=\"$(xdg-user-dir DESKTOP 2>/dev/null || echo \"$HOME/Desktop\")\"\n"
            "rm -f -- \"$DESKTOP/" + std::string(kAppId) + ".desktop\"\n"
            "rm -rf -- \"$HERE\"\n"
            "echo 'Eventide Browser has been removed.'\n",
            fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec |
                fs::perms::others_read | fs::perms::others_exec);

  progress(0.98, "Refreshing desktop caches");
  RunQuiet({"update-desktop-database", "-q", (paths.share / "applications").string()});
  RunQuiet({"gtk-update-icon-cache", "-q", "-t", "-f",
            (paths.share / "icons" / "hicolor").string()});
  if (!opt.system) RunQuiet({"kbuildsycoca6"});

  progress(1.0, "Done");
}

// Runs as the desktop user, never as root.
void CreateDesktopShortcut(const fs::path& payload, const fs::path& launcher) {
  const char* dir = g_get_user_special_dir(G_USER_DIRECTORY_DESKTOP);
  if (!dir || !fs::is_directory(dir)) return;
  const fs::path dst = fs::path(dir) / (std::string(kAppId) + ".desktop");
  WriteFile(dst, DesktopEntry(payload, launcher),
            fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec |
                fs::perms::others_read | fs::perms::others_exec);
  // GNOME/Nautilus also wants the file marked trusted; KDE uses the exec bit.
  RunQuiet({"gio", "set", dst.string(), "metadata::trusted", "true"});
}

fs::path SelfPath() {
  return fs::read_symlink("/proc/self/exe");
}

// ---------------------------------------------------------------------------
// GUI

enum class Page { kSetup, kProgress, kDone, kError };

struct Ui {
  GtkWidget* window = nullptr;
  GtkWidget* stack = nullptr;
  GtkWidget* opt_user = nullptr;
  GtkWidget* opt_system = nullptr;
  GtkWidget* path_label = nullptr;
  GtkWidget* desktop_check = nullptr;
  GtkWidget* menu_check = nullptr;
  GtkWidget* install_button = nullptr;
  GtkWidget* progress_bar = nullptr;
  GtkWidget* progress_text = nullptr;
  GtkWidget* percent = nullptr;
  GtkWidget* done_text = nullptr;
  GtkWidget* error_text = nullptr;
  GtkWidget* close_button = nullptr;

  fs::path payload;
  bool system = false;
  bool busy = false;
  std::string line_buffer;
  std::string last_error;
};

// `tracking` is letter-spacing in pixels. GTK 3 measures labels without
// letter-spacing, then wraps them at spaces to fit the too-small width, so
// tracked labels use non-breaking spaces (see also the note in style.css).
GtkWidget* Label(const char* text, const char* css_class, float xalign = 0,
                 double tracking = 0) {
  const std::string shown =
      tracking != 0 ? ReplaceAll(text, " ", "\u00A0") : std::string(text);
  GtkWidget* l = gtk_label_new(shown.c_str());
  gtk_label_set_xalign(GTK_LABEL(l), xalign);
  if (tracking != 0) {
    PangoAttrList* attrs = pango_attr_list_new();
    pango_attr_list_insert(attrs, pango_attr_letter_spacing_new(
                                      static_cast<int>(tracking * PANGO_SCALE)));
    gtk_label_set_attributes(GTK_LABEL(l), attrs);
    pango_attr_list_unref(attrs);
  }
  if (css_class) gtk_style_context_add_class(gtk_widget_get_style_context(l), css_class);
  return l;
}

void AddClass(GtkWidget* w, const char* c) {
  gtk_style_context_add_class(gtk_widget_get_style_context(w), c);
}

GtkWidget* Divider() {
  GtkWidget* d = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  AddClass(d, "divider");
  return d;
}

void UpdateScope(Ui* ui) {
  auto set = [](GtkWidget* w, bool on) {
    GtkStyleContext* c = gtk_widget_get_style_context(w);
    on ? gtk_style_context_add_class(c, "selected")
       : gtk_style_context_remove_class(c, "selected");
  };
  set(ui->opt_user, !ui->system);
  set(ui->opt_system, ui->system);
  gtk_label_set_text(GTK_LABEL(ui->path_label),
                     PathsFor(ui->system, {}).app.c_str());
}

GtkWidget* ScopeOption(const char* num, const char* name, const char* desc) {
  GtkWidget* button = gtk_button_new();
  AddClass(button, "option");
  gtk_button_set_relief(GTK_BUTTON(button), GTK_RELIEF_NONE);
  GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 24);
  GtkWidget* n = Label(num, "num");
  GtkWidget* text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
  gtk_box_pack_start(GTK_BOX(text), Label(name, "name"), FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(text), Label(desc, "desc"), FALSE, FALSE, 0);
  GtkWidget* dot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  AddClass(dot, "dot");
  gtk_widget_set_valign(dot, GTK_ALIGN_CENTER);
  gtk_widget_set_halign(dot, GTK_ALIGN_END);
  gtk_box_pack_start(GTK_BOX(row), n, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(row), text, TRUE, TRUE, 0);
  gtk_box_pack_end(GTK_BOX(row), dot, FALSE, FALSE, 0);
  gtk_container_add(GTK_CONTAINER(button), row);
  return button;
}

// Builds a right-hand page: step label, title, subtitle, body, footer.
GtkWidget* PageFrame(const char* step, const char* title, GtkWidget** subtitle_out,
                     const char* subtitle, GtkWidget* body, GtkWidget* footer) {
  GtkWidget* page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  AddClass(page, "page");
  gtk_widget_set_margin_start(page, 48);
  gtk_widget_set_margin_end(page, 46);
  gtk_widget_set_margin_top(page, 42);
  gtk_widget_set_margin_bottom(page, 28);
  GtkWidget* s = Label(step, "step", 0, 1);
  GtkWidget* t = Label(title, "title");
  gtk_widget_set_margin_top(t, 30);
  GtkWidget* sub = Label(subtitle, "subtitle");
  gtk_label_set_line_wrap(GTK_LABEL(sub), TRUE);
  gtk_label_set_max_width_chars(GTK_LABEL(sub), 60);
  gtk_widget_set_margin_top(sub, 8);
  if (subtitle_out) *subtitle_out = sub;
  // Header in its own non-expanding box so spare height never reaches it.
  GtkWidget* header = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_set_vexpand(header, FALSE);
  gtk_widget_set_valign(header, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(header), s, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(header), t, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(header), sub, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(page), header, FALSE, FALSE, 0);
  gtk_widget_set_vexpand(body, TRUE);
  gtk_widget_set_margin_top(body, 20);
  gtk_box_pack_start(GTK_BOX(page), body, TRUE, TRUE, 0);
  gtk_box_pack_end(GTK_BOX(page), footer, FALSE, FALSE, 0);
  GtkWidget* d = Divider();
  gtk_widget_set_margin_bottom(d, 10);
  gtk_box_pack_end(GTK_BOX(page), d, FALSE, FALSE, 0);
  return page;
}

GtkWidget* Footer(const char* label, GtkWidget* secondary, GtkWidget* primary) {
  GtkWidget* f = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
  gtk_widget_set_size_request(f, -1, 54);  // same height with or without buttons
  GtkWidget* l = Label(label, "footer-label", 0, 1);
  gtk_widget_set_valign(l, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(f), l, TRUE, TRUE, 0);
  if (primary) gtk_box_pack_end(GTK_BOX(f), primary, FALSE, FALSE, 0);
  if (secondary) gtk_box_pack_end(GTK_BOX(f), secondary, FALSE, FALSE, 0);
  return f;
}

GtkWidget* Button(const char* text, const char* css_class) {
  GtkWidget* b = gtk_button_new_with_label(text);
  AddClass(b, css_class);
  return b;
}

void ShowPage(Ui* ui, Page page) {
  static const char* names[] = {"setup", "progress", "done", "error"};
  gtk_stack_set_visible_child_name(GTK_STACK(ui->stack),
                                   names[static_cast<int>(page)]);
}

void OnProgressLine(Ui* ui, const std::string& line) {
  if (line.rfind("progress ", 0) == 0) {
    std::istringstream in(line.substr(9));
    double f = 0;
    in >> f;
    std::string text;
    std::getline(in, text);
    if (!text.empty() && text[0] == ' ') text.erase(0, 1);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(ui->progress_bar), f);
    gtk_label_set_text(GTK_LABEL(ui->progress_text), text.c_str());
    gtk_label_set_text(GTK_LABEL(ui->percent),
                       (std::to_string(static_cast<int>(f * 100 + 0.5)) + "%").c_str());
  } else if (line.rfind("error ", 0) == 0) {
    ui->last_error = line.substr(6);
  }
}

gboolean OnChildOutput(GIOChannel* ch, GIOCondition cond, gpointer data) {
  auto* ui = static_cast<Ui*>(data);
  if (cond & G_IO_IN) {
    gchar buf[4096];
    gsize n = 0;
    if (g_io_channel_read_chars(ch, buf, sizeof buf, &n, nullptr) ==
            G_IO_STATUS_NORMAL && n > 0) {
      ui->line_buffer.append(buf, n);
      size_t nl;
      while ((nl = ui->line_buffer.find('\n')) != std::string::npos) {
        OnProgressLine(ui, ui->line_buffer.substr(0, nl));
        ui->line_buffer.erase(0, nl + 1);
      }
      return G_SOURCE_CONTINUE;
    }
  }
  return G_SOURCE_REMOVE;
}

void OnChildExit(GPid pid, gint status, gpointer data) {
  auto* ui = static_cast<Ui*>(data);
  g_spawn_close_pid(pid);
  ui->busy = false;
  gtk_widget_set_sensitive(ui->close_button, TRUE);
  GError* err = nullptr;
  if (g_spawn_check_wait_status(status, &err)) {
    const fs::path launcher = PathsFor(ui->system, {}).bin / kLauncher;
    if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ui->desktop_check))) {
      try {
        CreateDesktopShortcut(ui->payload, launcher);
      } catch (const std::exception&) {
        // A missing desktop shortcut is not worth failing the install for.
      }
    }
    const std::string text = "Installed to " + PathsFor(ui->system, {}).app.string() +
                             ". Find it in your application menu, or run " +
                             kLauncher + ".";
    gtk_label_set_text(GTK_LABEL(ui->done_text), text.c_str());
    ShowPage(ui, Page::kDone);
  } else {
    std::string msg = ui->last_error;
    if (msg.empty()) {
      // pkexec exits 126 when the user cancels authentication.
      msg = (ui->system && err && err->code == 126)
                ? "Administrator approval was cancelled."
                : "The installer stopped unexpectedly.";
    }
    gtk_label_set_text(GTK_LABEL(ui->error_text), msg.c_str());
    ShowPage(ui, Page::kError);
  }
  if (err) g_error_free(err);
}

void StartInstall(Ui* ui) {
  std::vector<std::string> argv;
  if (ui->system) argv.push_back("pkexec");
  argv.push_back(SelfPath().string());
  argv.push_back("--unattended");
  argv.push_back(std::string("--scope=") + (ui->system ? "system" : "user"));
  argv.push_back("--payload=" + ui->payload.string());
  if (!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ui->menu_check))) {
    argv.push_back("--no-menu");
  }
  std::vector<char*> args;
  for (auto& a : argv) args.push_back(a.data());
  args.push_back(nullptr);

  GPid pid;
  gint out_fd;
  GError* err = nullptr;
  if (!g_spawn_async_with_pipes(
          nullptr, args.data(), nullptr,
          static_cast<GSpawnFlags>(G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_SEARCH_PATH),
          nullptr, nullptr, &pid, nullptr, &out_fd, nullptr, &err)) {
    gtk_label_set_text(GTK_LABEL(ui->error_text), err->message);
    g_error_free(err);
    ShowPage(ui, Page::kError);
    return;
  }
  ui->busy = true;
  ui->last_error.clear();
  ui->line_buffer.clear();
  gtk_widget_set_sensitive(ui->close_button, FALSE);
  gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(ui->progress_bar), 0);
  gtk_label_set_text(GTK_LABEL(ui->progress_text),
                     ui->system ? "Waiting for administrator approval" : "Starting");
  gtk_label_set_text(GTK_LABEL(ui->percent), "0%");
  ShowPage(ui, Page::kProgress);

  GIOChannel* ch = g_io_channel_unix_new(out_fd);
  g_io_channel_set_close_on_unref(ch, TRUE);
  g_io_channel_set_encoding(ch, nullptr, nullptr);
  g_io_add_watch(ch, static_cast<GIOCondition>(G_IO_IN | G_IO_HUP | G_IO_ERR),
                 OnChildOutput, ui);
  g_io_channel_unref(ch);
  g_child_watch_add(pid, OnChildExit, ui);
}

gboolean OnDrag(GtkWidget* w, GdkEventButton* ev, gpointer) {
  if (ev->type == GDK_BUTTON_PRESS && ev->button == 1) {
    gtk_window_begin_move_drag(GTK_WINDOW(gtk_widget_get_toplevel(w)), ev->button,
                               static_cast<gint>(ev->x_root),
                               static_cast<gint>(ev->y_root), ev->time);
    return TRUE;
  }
  return FALSE;
}

GtkWidget* BuildSidebar() {
  GtkWidget* side = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  AddClass(side, "sidebar");
  gtk_widget_set_size_request(side, 312, -1);
  GtkWidget* inner = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_set_margin_start(inner, 34);
  gtk_widget_set_margin_end(inner, 32);
  gtk_widget_set_margin_top(inner, 26);
  gtk_widget_set_margin_bottom(inner, 34);
  gtk_box_pack_start(GTK_BOX(side), inner, TRUE, TRUE, 0);

  gtk_box_pack_start(GTK_BOX(inner), Label("eventide", "wordmark", 0, -1), FALSE, FALSE, 0);

  GdkPixbuf* logo = gdk_pixbuf_new_from_resource_at_scale(
      (std::string(kResources) + "eventide-logo.png").c_str(), 224, 224, TRUE,
      nullptr);
  GtkWidget* image = logo ? gtk_image_new_from_pixbuf(logo) : gtk_image_new();
  if (logo) g_object_unref(logo);
  gtk_widget_set_valign(image, GTK_ALIGN_CENTER);
  gtk_box_pack_start(GTK_BOX(inner), image, TRUE, TRUE, 0);

  gtk_box_pack_start(GTK_BOX(inner), Divider(), FALSE, FALSE, 0);
  GtkWidget* t = Label("BROWSER", "side-title", 0, 1);
  gtk_widget_set_margin_top(t, 22);
  gtk_box_pack_start(GTK_BOX(inner), t, FALSE, FALSE, 0);
  GtkWidget* meta = Label(EVENTIDE_VERSION "   /   LINUX x64", "side-meta", 0, 0.5);
  gtk_widget_set_margin_top(meta, 10);
  gtk_box_pack_start(GTK_BOX(inner), meta, FALSE, FALSE, 0);
  return side;
}

GtkWidget* BuildSetupPage(Ui* ui, bool can_system) {
  GtkWidget* body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  ui->opt_user = ScopeOption("01", "Just me", "No administrator access needed.");
  ui->opt_system = ScopeOption(
      "02", "Everyone on this computer",
      can_system ? "All accounts. Requires administrator approval."
                 : "Unavailable: pkexec (polkit) was not found.");
  gtk_widget_set_sensitive(ui->opt_system, can_system);
  gtk_widget_set_margin_bottom(ui->opt_user, 12);
  gtk_box_pack_start(GTK_BOX(body), ui->opt_user, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(body), ui->opt_system, FALSE, FALSE, 0);
  g_signal_connect_swapped(ui->opt_user, "clicked", G_CALLBACK(+[](Ui* u) {
                             u->system = false;
                             UpdateScope(u);
                           }), ui);
  g_signal_connect_swapped(ui->opt_system, "clicked", G_CALLBACK(+[](Ui* u) {
                             u->system = true;
                             UpdateScope(u);
                           }), ui);

  GtkWidget* sec = Label("INSTALL LOCATION", "section", 0, 1);
  gtk_widget_set_margin_top(sec, 22);
  gtk_box_pack_start(GTK_BOX(body), sec, FALSE, FALSE, 0);
  ui->path_label = Label("", "path");
  gtk_label_set_selectable(GTK_LABEL(ui->path_label), TRUE);
  gtk_label_set_ellipsize(GTK_LABEL(ui->path_label), PANGO_ELLIPSIZE_MIDDLE);
  gtk_widget_set_margin_top(ui->path_label, 10);
  gtk_box_pack_start(GTK_BOX(body), ui->path_label, FALSE, FALSE, 0);

  GtkWidget* checks = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_box_set_homogeneous(GTK_BOX(checks), TRUE);
  gtk_widget_set_margin_top(checks, 18);
  ui->desktop_check = gtk_check_button_new_with_label("Desktop shortcut");
  ui->menu_check = gtk_check_button_new_with_label("Application menu entry");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->menu_check), TRUE);
  gtk_widget_set_halign(ui->desktop_check, GTK_ALIGN_START);
  gtk_widget_set_halign(ui->menu_check, GTK_ALIGN_START);
  gtk_box_pack_start(GTK_BOX(checks), ui->desktop_check, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(checks), ui->menu_check, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(body), checks, FALSE, FALSE, 0);

  ui->install_button = Button("Install", "primary");
  g_signal_connect_swapped(ui->install_button, "clicked", G_CALLBACK(StartInstall), ui);
  return PageFrame("01 / SETUP", "Install Eventide", nullptr,
                   "Choose who can use this browser.", body,
                   Footer("OFFLINE INSTALLER", nullptr, ui->install_button));
}

GtkWidget* BuildProgressPage(Ui* ui) {
  GtkWidget* body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_set_valign(body, GTK_ALIGN_CENTER);
  GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  ui->progress_text = Label("", "subtitle");
  ui->percent = Label("0%", "percent", 1);
  gtk_box_pack_start(GTK_BOX(row), ui->progress_text, TRUE, TRUE, 0);
  gtk_box_pack_end(GTK_BOX(row), ui->percent, FALSE, FALSE, 0);
  ui->progress_bar = gtk_progress_bar_new();
  gtk_widget_set_margin_top(ui->progress_bar, 12);
  gtk_box_pack_start(GTK_BOX(body), row, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(body), ui->progress_bar, FALSE, FALSE, 0);
  return PageFrame("02 / INSTALLING", "Installing Eventide", nullptr,
                   "This only takes a moment.", body,
                   Footer("OFFLINE INSTALLER", nullptr, nullptr));
}

void LaunchBrowser(Ui* ui) {
  const fs::path launcher = PathsFor(ui->system, {}).app / kLauncher;
  std::string path = launcher.string();
  gchar* argv[] = {path.data(), nullptr};
  g_spawn_async(nullptr, argv, nullptr, G_SPAWN_DEFAULT, nullptr, nullptr,
                nullptr, nullptr);
  gtk_widget_destroy(ui->window);
}

GtkWidget* BuildDonePage(Ui* ui) {
  GtkWidget* body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget* launch = Button("Launch Eventide", "primary");
  GtkWidget* close = Button("Close", "secondary");
  g_signal_connect_swapped(launch, "clicked", G_CALLBACK(LaunchBrowser), ui);
  g_signal_connect_swapped(close, "clicked", G_CALLBACK(gtk_widget_destroy), ui->window);
  return PageFrame("03 / DONE", "Eventide is ready", &ui->done_text,
                   "Installed.", body, Footer("CHROMIUM INSIDE", close, launch));
}

GtkWidget* BuildErrorPage(Ui* ui) {
  GtkWidget* body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  ui->error_text = Label("", "error-text");
  gtk_label_set_line_wrap(GTK_LABEL(ui->error_text), TRUE);
  gtk_label_set_selectable(GTK_LABEL(ui->error_text), TRUE);
  gtk_box_pack_start(GTK_BOX(body), ui->error_text, FALSE, FALSE, 0);
  GtkWidget* back = Button("Back", "primary");
  g_signal_connect_swapped(back, "clicked", G_CALLBACK(+[](Ui* u) {
                             ShowPage(u, Page::kSetup);
                           }), ui);
  return PageFrame("01 / SETUP", "Installation failed", nullptr,
                   "Nothing was changed outside the install location.", body,
                   Footer("OFFLINE INSTALLER", nullptr, back));
}

void LoadCss() {
  GtkCssProvider* css = gtk_css_provider_new();
  gtk_css_provider_load_from_resource(css, (std::string(kResources) + "style.css").c_str());
  gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),
                                            GTK_STYLE_PROVIDER(css),
                                            GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref(css);
  g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme",
               TRUE, nullptr);
}

// Builds the whole window content into `window` (a toplevel or offscreen).
void BuildUi(Ui* ui, GtkWidget* window) {
  ui->window = window;
  AddClass(window, "eventide");
  gtk_window_set_title(GTK_WINDOW(window), "Install Eventide Browser");
  gtk_window_set_default_size(GTK_WINDOW(window), 912, 607);
  gtk_window_set_resizable(GTK_WINDOW(window), FALSE);

  GtkWidget* drag = gtk_event_box_new();
  g_signal_connect(drag, "button-press-event", G_CALLBACK(OnDrag), nullptr);
  gtk_container_add(GTK_CONTAINER(window), drag);

  GtkWidget* root = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_size_request(root, 912, 607);
  gtk_container_add(GTK_CONTAINER(drag), root);
  gtk_box_pack_start(GTK_BOX(root), BuildSidebar(), FALSE, FALSE, 0);

  GtkWidget* overlay = gtk_overlay_new();
  gtk_box_pack_start(GTK_BOX(root), overlay, TRUE, TRUE, 0);
  ui->stack = gtk_stack_new();
  gtk_stack_set_transition_type(GTK_STACK(ui->stack),
                                GTK_STACK_TRANSITION_TYPE_CROSSFADE);
  gtk_container_add(GTK_CONTAINER(overlay), ui->stack);

  const bool can_system = g_find_program_in_path("pkexec") != nullptr;
  gtk_stack_add_named(GTK_STACK(ui->stack), BuildSetupPage(ui, can_system), "setup");
  gtk_stack_add_named(GTK_STACK(ui->stack), BuildProgressPage(ui), "progress");
  gtk_stack_add_named(GTK_STACK(ui->stack), BuildDonePage(ui), "done");
  gtk_stack_add_named(GTK_STACK(ui->stack), BuildErrorPage(ui), "error");

  ui->close_button = Button("×", "close");
  gtk_widget_set_tooltip_text(ui->close_button, "Close");
  gtk_widget_set_halign(ui->close_button, GTK_ALIGN_END);
  gtk_widget_set_valign(ui->close_button, GTK_ALIGN_START);
  gtk_widget_set_margin_top(ui->close_button, 12);
  gtk_widget_set_margin_end(ui->close_button, 12);
  g_signal_connect_swapped(ui->close_button, "clicked", G_CALLBACK(gtk_widget_destroy),
                           window);
  gtk_overlay_add_overlay(GTK_OVERLAY(overlay), ui->close_button);

  UpdateScope(ui);
}

// Keeps the window open while files are being copied.
gboolean OnDeleteEvent(GtkWidget*, GdkEvent*, gpointer data) {
  return static_cast<Ui*>(data)->busy ? TRUE : FALSE;
}

// ---------------------------------------------------------------------------
// entry points

struct Args {
  bool unattended = false;
  std::string scope = "user";
  bool menu = true;
  bool desktop = false;
  fs::path payload;
  fs::path root;
  std::string screenshot;
  std::string page = "setup";
};

int RunUnattended(const Args& a) {
  InstallOptions opt{a.payload, a.scope == "system", a.menu, a.root};
  try {
    Install(opt, [](double f, const std::string& text) {
      std::printf("progress %.3f %s\n", f, text.c_str());
      std::fflush(stdout);
    });
    if (a.desktop && !opt.system) {
      CreateDesktopShortcut(opt.payload, PathsFor(false, {}).bin / kLauncher);
    }
  } catch (const std::exception& e) {
    std::printf("error %s\n", e.what());
    std::fflush(stdout);
    return 1;
  }
  std::printf("done %s\n", PathsFor(opt.system, opt.root).app.c_str());
  return 0;
}

int RunScreenshot(Ui* ui, const Args& a) {
  GtkWidget* win = gtk_offscreen_window_new();
  BuildUi(ui, win);
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui->desktop_check), TRUE);
  gtk_stack_set_transition_type(GTK_STACK(ui->stack), GTK_STACK_TRANSITION_TYPE_NONE);
  gtk_widget_show_all(win);  // stack pages must be visible before switching
  if (a.page == "progress") {
    OnProgressLine(ui, "progress 0.62 Copying browser files");
    ShowPage(ui, Page::kProgress);
  } else if (a.page == "done") {
    gtk_label_set_text(GTK_LABEL(ui->done_text),
                       ("Installed to " + PathsFor(false, {}).app.string() +
                        ". Find it in your application menu, or run eventide-browser.")
                           .c_str());
    ShowPage(ui, Page::kDone);
  } else if (a.page == "error") {
    gtk_label_set_text(GTK_LABEL(ui->error_text), "Administrator approval was cancelled.");
    ShowPage(ui, Page::kError);
  } else if (a.page == "system") {
    ui->system = true;
    UpdateScope(ui);
  }
  for (int i = 0; i < 50; ++i) {
    while (gtk_events_pending()) gtk_main_iteration();
    g_usleep(10000);
  }
  GdkPixbuf* pb = gtk_offscreen_window_get_pixbuf(GTK_OFFSCREEN_WINDOW(win));
  if (!pb || !gdk_pixbuf_save(pb, a.screenshot.c_str(), "png", nullptr, nullptr)) {
    std::cerr << "screenshot failed\n";
    return 1;
  }
  g_object_unref(pb);
  return 0;
}

Args ParseArgs(int argc, char** argv) {
  Args a;
  a.payload = SelfPath().parent_path() / "payload";
  for (int i = 1; i < argc; ++i) {
    const std::string s = argv[i];
    auto val = [&](const char* key) -> const char* {
      const size_t n = std::char_traits<char>::length(key);
      return s.compare(0, n, key) == 0 ? argv[i] + n : nullptr;
    };
    if (s == "--unattended") a.unattended = true;
    else if (s == "--no-menu") a.menu = false;
    else if (s == "--desktop-shortcut") a.desktop = true;
    else if (const char* v = val("--scope=")) a.scope = v;
    else if (const char* v = val("--payload=")) a.payload = fs::absolute(v);
    else if (const char* v = val("--root=")) a.root = fs::absolute(v);
    else if (const char* v = val("--screenshot=")) a.screenshot = v;
    else if (const char* v = val("--page=")) a.page = v;
    else if (s == "--help" || s == "-h") {
      std::cout << "Eventide Browser " EVENTIDE_VERSION " installer\n\n"
                   "  eventide-installer                 graphical installer\n"
                   "  eventide-installer --unattended [--scope=user|system]\n"
                   "                     [--no-menu] [--desktop-shortcut]\n"
                   "                     [--payload=DIR]\n";
      std::exit(0);
    } else {
      std::cerr << "unknown option: " << s << "\n";
      std::exit(2);
    }
  }
  if (a.scope != "user" && a.scope != "system") {
    std::cerr << "--scope must be user or system\n";
    std::exit(2);
  }
  return a;
}

}  // namespace

int main(int argc, char** argv) {
  Args args = ParseArgs(argc, argv);
  if (args.unattended) return RunUnattended(args);

  gtk_init(&argc, &argv);
  LoadCss();
  Ui ui;
  ui.payload = args.payload;
  if (!args.screenshot.empty()) return RunScreenshot(&ui, args);

  GtkWidget* win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
  gtk_window_set_position(GTK_WINDOW(win), GTK_WIN_POS_CENTER);
  gtk_window_set_icon_name(GTK_WINDOW(win), kAppId);
  BuildUi(&ui, win);
  g_signal_connect(win, "delete-event", G_CALLBACK(OnDeleteEvent), &ui);
  g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), nullptr);
  gtk_widget_show_all(win);
  gtk_main();
  return 0;
}
