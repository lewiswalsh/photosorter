#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include <libexif/exif-data.h>

#define BUF_SIZE 65536


// Copies a file byte-for-byte. Returns 0 on success, -1 on open failure or short write.
int copy_file(const char *src, const char *dest) {
    FILE *in = fopen(src, "rb");
    if (!in) return -1;
    FILE *out = fopen(dest, "wb");
    if (!out) {
        fclose(in);
        return -1;
    }

    char buf[BUF_SIZE];
    size_t bytes;
    while ((bytes = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, bytes, out) != bytes) {
            fclose(in);
            fclose(out);
            return -1;
        }
    }

    fclose(in);
    fclose(out);
    return 0;
}


// Creates `path` if it does not already exist (mode 0755).
void ensure_dir(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) {
        mkdir(path, 0755);
    }
}


// Extracts year and month from a photo file's EXIF data, falling back to stat() mtime.
// Tries DateTimeOriginal (IFD_EXIF), DateTime (IFD_0), DateTimeDigitized (IFD_EXIF) in order.
// Returns 0 on success with *year and *month set, -1 if date cannot be determined.
int get_photo_date_ym(const char *filepath, int *year, int *month) {
    ExifData *ed = exif_data_new_from_file(filepath);
    if (ed) {
        ExifEntry *entry = NULL;

        // DateTimeOriginal lives in IFD_EXIF (not IFD_0 — a common mistake)
        if (!entry)
            entry = exif_content_get_entry(ed->ifd[EXIF_IFD_EXIF], EXIF_TAG_DATE_TIME_ORIGINAL);
        if (!entry)
            entry = exif_content_get_entry(ed->ifd[EXIF_IFD_0], EXIF_TAG_DATE_TIME);
        if (!entry)
            entry = exif_content_get_entry(ed->ifd[EXIF_IFD_EXIF], EXIF_TAG_DATE_TIME_DIGITIZED);

        if (entry) {
            char buf[32];
            exif_entry_get_value(entry, buf, sizeof(buf));
            int day;
            // EXIF date format: "YYYY:MM:DD HH:MM:SS"
            if (sscanf(buf, "%d:%d:%d", year, month, &day) == 3) {
                exif_data_unref(ed);
                return 0;
            }
        }

        exif_data_unref(ed);
    }

    // Fallback: use file modification time from stat()
    struct stat st;
    if (stat(filepath, &st) != 0) return -1;
    struct tm *tm = localtime(&st.st_mtime);
    *year  = tm->tm_year + 1900;
    *month = tm->tm_mon + 1;
    return 0;
}


// Iterates every regular file in `src`, extracts its date, and copies it to
// `dest/<YYYY>/<MM>/<filename>`, creating subdirectories as needed.
void sortFiles(const char *src, const char *dest) {
    DIR *dir = opendir(src);
    if (!dir) {
        perror("opendir");
        return;
    }

    ensure_dir(dest);

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_type != DT_REG) { continue; } // skip ".", "..", and subdirs

        char filepath[1024];
        snprintf(filepath, sizeof(filepath), "%s/%s", src, entry->d_name);

        int year, month;
        if (get_photo_date_ym(filepath, &year, &month) != 0) {
            fprintf(stderr, "Skipping %s: could not determine date\n", entry->d_name);
            continue;
        }

        char year_str[8], month_str[4];
        snprintf(year_str,  sizeof(year_str),  "%04d", year);
        snprintf(month_str, sizeof(month_str), "%02d", month);

        char year_dir[1024];
        snprintf(year_dir, sizeof(year_dir), "%s/%s", dest, year_str);
        ensure_dir(year_dir);

        char target[1024];
        snprintf(target, sizeof(target), "%s/%s", year_dir, month_str);
        ensure_dir(target);

        char targetfn[1024];
        snprintf(targetfn, sizeof(targetfn), "%s/%s", target, entry->d_name);

        if (copy_file(filepath, targetfn) != 0) {
            fprintf(stderr, "Failed to copy %s\n", entry->d_name);
        }
    }

    closedir(dir);
}

int main() {
    const char *src  = "./src";
    const char *dest = "./dest";

    sortFiles(src, dest);
    return 0;
}
