// Windows (the PC test version): file names arrive as UTF-8 (Godot); the C library wants the system code page, so
// every file call goes through the wide (UTF-16) Windows functions - a user name or folder in Hebrew still works.
// rename() on Windows also refuses to replace a file, which saving over an old save needs.
// Nothing here is used on Linux / Android.
#ifdef _WIN32
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include <direct.h>
#include <sys/stat.h>
static int wide(const char *s, wchar_t *out, int n) { return MultiByteToWideChar(CP_UTF8, 0, s, -1, out, n) > 0; }
FILE *ut_fopen(const char *path, const char *mode) {
  wchar_t p[1100], m[16]; if (!wide(path, p, 1100) || !wide(mode, m, 16)) return NULL; return _wfopen(p, m); }
int ut_remove(const char *path) { wchar_t p[1100]; if (!wide(path, p, 1100)) return -1; return _wremove(p); }
int ut_rename(const char *a, const char *b) {
  wchar_t p[1100], q[1100]; if (!wide(a, p, 1100) || !wide(b, q, 1100)) return -1;
  return MoveFileExW(p, q, MOVEFILE_REPLACE_EXISTING) ? 0 : -1; }
int ut_mkdir(const char *path) { wchar_t p[1100]; if (!wide(path, p, 1100)) return -1; return _wmkdir(p); }
int ut_is_file(const char *path) { wchar_t p[1100]; struct _stat st; if (!wide(path, p, 1100)) return 0; return _wstat(p, &st) == 0 && (st.st_mode & _S_IFREG); }
#else
typedef int ut_win32_unused;
#endif
