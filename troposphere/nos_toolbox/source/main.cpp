#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <switch.h>
#include <curl/curl.h>
#include <jansson.h>
#include <archive.h>
#include <archive_entry.h>

struct ShopApp {
    std::string name;
    std::string author;
    std::string category;
    std::string github_repo;
    std::string asset_match;
    std::string install_dir;
};

static std::string BuildShopUrl() {
    std::string s = "https://";
    s += "raw.githubusercontent.";
    s += "com/tegravex/NeutOS/master/shop/apps.json";
    return s;
}

static std::string BuildApiBase() {
    std::string s = "https://";
    s += "api.github.";
    s += "com/repos/";
    return s;
}

static const std::string kShopUrl         = BuildShopUrl();
static const std::string kApiBase         = BuildApiBase();
static constexpr const char *kVersionFile = "sdmc:/neutos/version.txt";

static void EnsureDirRecursive(const std::string &dir) {
    std::string cur;
    for (size_t i = 0; i < dir.size(); ++i) {
        cur.push_back(dir[i]);
        if (dir[i] == '/' && cur.size() > 6) mkdir(cur.c_str(), 0777);
    }
    if (!cur.empty() && cur.back() != '/') mkdir(cur.c_str(), 0777);
}

static size_t WriteMemCb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    auto *out = static_cast<std::string *>(userdata);
    out->append(static_cast<char *>(ptr), size * nmemb);
    return size * nmemb;
}

static size_t WriteFileCb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    return std::fwrite(ptr, size, nmemb, static_cast<FILE *>(userdata));
}

static bool HttpGetString(const std::string &url, std::string &out) {
    out.clear();
    CURL *curl = curl_easy_init();
    if (!curl) return false;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "N-OS-Toolbox/1.0");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteMemCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &out);
    CURLcode res = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(curl);
    return res == CURLE_OK && code >= 200 && code < 300;
}

static bool HttpDownloadFile(const std::string &url, const std::string &dest) {
    FILE *fp = std::fopen(dest.c_str(), "wb");
    if (!fp) return false;
    CURL *curl = curl_easy_init();
    if (!curl) { std::fclose(fp); return false; }
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "N-OS-Toolbox/1.0");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteFileCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, fp);
    CURLcode res = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(curl);
    std::fclose(fp);
    return res == CURLE_OK && code >= 200 && code < 300;
}

static bool ExtractZip(const std::string &zip_path, const std::string &dest_root) {
    struct archive *a = archive_read_new();
    archive_read_support_format_all(a);
    archive_read_support_filter_all(a);
    if (archive_read_open_filename(a, zip_path.c_str(), 10240) != ARCHIVE_OK) {
        archive_read_free(a);
        return false;
    }

    struct archive_entry *entry = nullptr;
    std::vector<u8> buf(0x10000);
    while (archive_read_next_header(a, &entry) == ARCHIVE_OK) {
        const char *pathname = archive_entry_pathname(entry);
        if (!pathname) continue;

        std::string full = dest_root;
        if (!full.empty() && full.back() != '/') full.push_back('/');
        full += pathname;

        if (archive_entry_filetype(entry) == AE_IFDIR || (!full.empty() && full.back() == '/')) {
            EnsureDirRecursive(full);
            archive_read_data_skip(a);
        } else {
            size_t slash = full.find_last_of('/');
            if (slash != std::string::npos) EnsureDirRecursive(full.substr(0, slash));
            if (full == "sdmc:/switch/NOS-Toolbox/NOS-Toolbox.nro") full += ".new";
            FILE *out = std::fopen(full.c_str(), "wb");
            if (out) {
                la_ssize_t r = 0;
                while ((r = archive_read_data(a, buf.data(), buf.size())) > 0) {
                    std::fwrite(buf.data(), 1, static_cast<size_t>(r), out);
                }
                std::fclose(out);
            } else {
                archive_read_data_skip(a);
            }
        }
    }
    archive_read_close(a);
    archive_read_free(a);
    return true;
}

static bool ResolveLatestReleaseAsset(const std::string &repo, const std::string &match, std::string &tag_out, std::string &url_out) {
    std::string body;
    if (!HttpGetString(kApiBase + repo + "/releases/latest", body)) return false;
    json_error_t err{};
    json_t *root = json_loads(body.c_str(), 0, &err);
    if (!root) return false;

    const char *tag = json_string_value(json_object_get(root, "tag_name"));
    if (tag) tag_out = tag;

    json_t *assets = json_object_get(root, "assets");
    bool found = false;
    if (json_is_array(assets)) {
        size_t idx = 0;
        json_t *val = nullptr;
        json_array_foreach(assets, idx, val) {
            const char *aname = json_string_value(json_object_get(val, "name"));
            const char *durl  = json_string_value(json_object_get(val, "browser_download_url"));
            if (aname && durl && (match.empty() || std::strstr(aname, match.c_str()) != nullptr)) {
                url_out = durl;
                found = true;
                break;
            }
        }
    }
    json_decref(root);
    return found;
}
static std::string ReadInstalledVersion() {
    FILE *f = std::fopen(kVersionFile, "rb");
    if (!f) return "unknown";
    char buf[128]{};
    size_t n = std::fread(buf, 1, sizeof(buf) - 1, f);
    std::fclose(f);
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' ')) buf[--n] = '\0';
    return buf[0] ? std::string(buf) : "unknown";
}

static void WriteInstalledVersion(const std::string &ver) {
    EnsureDirRecursive("sdmc:/neutos");
    FILE *f = std::fopen(kVersionFile, "wb");
    if (!f) return;
    std::fwrite(ver.data(), 1, ver.size(), f);
    std::fclose(f);
}

static std::vector<ShopApp> LoadShopCatalog() {
    std::vector<ShopApp> apps;
    std::string body;
    if (!HttpGetString(kShopUrl, body)) return apps;
    json_error_t err{};
    json_t *root = json_loads(body.c_str(), 0, &err);
    if (!root) return apps;
    json_t *arr = json_object_get(root, "apps");
    if (json_is_array(arr)) {
        size_t i = 0;
        json_t *item = nullptr;
        json_array_foreach(arr, i, item) {
            ShopApp a;
            const char *v = nullptr;
            if ((v = json_string_value(json_object_get(item, "name"))))        a.name = v;
            if ((v = json_string_value(json_object_get(item, "author"))))      a.author = v;
            if ((v = json_string_value(json_object_get(item, "category"))))    a.category = v;
            if ((v = json_string_value(json_object_get(item, "github_repo")))) a.github_repo = v;
            if ((v = json_string_value(json_object_get(item, "asset_match")))) a.asset_match = v;
            if ((v = json_string_value(json_object_get(item, "install_dir")))) a.install_dir = v;
            if (!a.name.empty() && !a.github_repo.empty()) apps.push_back(std::move(a));
        }
    }
    json_decref(root);
    return apps;
}

int main(int argc, char *argv[]) {
    socketInitializeDefault();
    curl_global_init(CURL_GLOBAL_DEFAULT);
    consoleInit(NULL);

    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);

    std::string installed_ver = ReadInstalledVersion();
    std::string latest_tag = "press [X] to check";
    std::string latest_zip_url;
    std::string status = "Press [X] for N-OS updates, [Y] to load App Shop.";
    std::vector<ShopApp> shop_apps;
    int cursor = 0;

    auto draw = [&]() {
        consoleClear();
        std::printf("\x1b[1;2H=== N-OS Toolbox (tegravex/NeutOS) ===\n\n");
        std::printf("  Installed N-OS : %s\n", installed_ver.c_str());
        std::printf("  Latest GitHub  : %s\n\n", latest_tag.c_str());
        std::printf("  [X] Check / Install N-OS Update\n");
        std::printf("  [Y] Refresh .nro App Shop (%zu apps)\n", shop_apps.size());
        std::printf("  [A] Install Selected App   [+] Exit\n\n");
        std::printf("  Status: %s\n\n", status.c_str());
        std::printf("  --- N-OS App Shop ---\n");
        for (size_t i = 0; i < shop_apps.size(); ++i) {
            std::printf("  %c %s (%s) [%s]\n",
                        static_cast<int>(i) == cursor ? '>' : ' ',
                        shop_apps[i].name.c_str(),
                        shop_apps[i].author.c_str(),
                        shop_apps[i].category.c_str());
        }
        consoleUpdate(NULL);
    };

    draw();

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);
        if (kDown & HidNpadButton_Plus) break;

        if ((kDown & HidNpadButton_Down) && !shop_apps.empty()) {
            cursor = (cursor + 1) % static_cast<int>(shop_apps.size());
            draw();
        }
        if ((kDown & HidNpadButton_Up) && !shop_apps.empty()) {
            cursor = (cursor - 1 + static_cast<int>(shop_apps.size())) % static_cast<int>(shop_apps.size());
            draw();
        }
        if (kDown & HidNpadButton_X) {
            status = "Checking tegravex/NeutOS releases...";
            draw();
            if (ResolveLatestReleaseAsset("tegravex/NeutOS", ".zip", latest_tag, latest_zip_url)) {
                if (latest_tag == installed_ver) {
                    status = "N-OS is already up to date (" + installed_ver + ").";
                } else {
                    status = "Downloading " + latest_tag + "...";
                    draw();
                    EnsureDirRecursive("sdmc:/neutos/tmp");
                    const std::string tmp_zip = "sdmc:/neutos/tmp/update.zip";
                    if (HttpDownloadFile(latest_zip_url, tmp_zip) && ExtractZip(tmp_zip, "sdmc:/")) {
                        WriteInstalledVersion(latest_tag);
                        installed_ver = latest_tag;
                        status = "Updated to " + latest_tag + "! Reboot console to apply.";
                    } else {
                        status = "Failed downloading or extracting release zip.";
                    }
                }
            } else {
                status = "No release .zip found on tegravex/NeutOS.";
            }
            draw();
        }
        if (kDown & HidNpadButton_Y) {
            status = "Loading shop/apps.json...";
            draw();
            shop_apps = LoadShopCatalog();
            cursor = 0;
            status = shop_apps.empty() ? "Failed to load shop/apps.json." : "Shop loaded!";
            draw();
        }
        if ((kDown & HidNpadButton_A) && !shop_apps.empty()) {
            const auto &app = shop_apps[cursor];
            status = "Fetching " + app.name + " from " + app.github_repo + "...";
            draw();
            std::string tag, asset_url;
            if (ResolveLatestReleaseAsset(app.github_repo, app.asset_match, tag, asset_url)) {
                EnsureDirRecursive(app.install_dir);
                if (asset_url.size() >= 4 && asset_url.substr(asset_url.size() - 4) == ".zip") {
                    EnsureDirRecursive("sdmc:/neutos/tmp");
                    const std::string tmp_zip = "sdmc:/neutos/tmp/app.zip";
                    if (HttpDownloadFile(asset_url, tmp_zip) && ExtractZip(tmp_zip, "sdmc:/")) {
                        status = "Installed " + app.name + " (" + tag + ")!";
                    } else {
                        status = "Failed extracting " + app.name + ".";
                    }
                } else {
                    std::string out_nro = app.install_dir;
                    if (!out_nro.empty() && out_nro.back() != '/') out_nro.push_back('/');
                    out_nro += app.asset_match.empty() ? (app.name + ".nro") : app.asset_match;
                    if (out_nro == "sdmc:/switch/NOS-Toolbox/NOS-Toolbox.nro") out_nro += ".new";
                    if (HttpDownloadFile(asset_url, out_nro)) {
                        status = "Installed " + app.name + " (" + tag + ")!";
                    } else {
                        status = "Failed downloading " + app.name + ".";
                    }
                }
            } else {
                status = "Could not resolve latest release asset for " + app.name + ".";
            }
            draw();
        }
    }

    consoleExit(NULL);
    curl_global_cleanup();
    socketExit();
    return 0;
}