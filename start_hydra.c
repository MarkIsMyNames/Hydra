#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

//Basic constants needed to load config
#define BUFFER_SIZE             256                 // General purpose buffer
#define SMALL_BUFFER_JSON       16                  // Longest the spawn_counts and log levels Strings can be
#define JSON_BUFFER_SIZE        4096                // Buffer for entire config.json
#define TIMESTAMP_SIZE          32                  // Buffer for formatted timestamps
#define JSON_FILE_LOCATION      "./config.json"     // Location of JSON
#define NULL_BYTE               '\0'                // Indicate the end of a string
#define DATE_FORMAT_LENGTH      64
#define LOG_LEVELS_NAME         { "DEBUG", "INFO", "WARN", "ERROR", "CRITICAL" }

// Log levels
typedef enum { LOG_DEBUG, LOG_INFO, LOG_WARN, LOG_ERROR, LOG_CRITICAL } LogLevel;

// Config loaded
typedef struct {
    char script_path[BUFFER_SIZE];
    char pid_file[BUFFER_SIZE];
    char log_file[BUFFER_SIZE];
    char python_cmd[BUFFER_SIZE];   // Python interpreter command
    char date_format[DATE_FORMAT_LENGTH];
    int spawn_count;                // Number of instances to spawn
    LogLevel min_log_level;         // Minimum level to log
} Config;

static Config config;
static pthread_mutex_t log_mutex = PTHREAD_MUTEX_INITIALIZER;
static const char* log_level_names[] = LOG_LEVELS_NAME;

// Ignore termination signals
static const struct sigaction sig_ignore = {
    .sa_handler = SIG_IGN,
    .sa_flags = 0,
};

// Simple JSON value extractor
static int json_get(const char* json, const char* key, char* out, const size_t out_size) {
    // Build pattern to search for: "key"
    char pattern[BUFFER_SIZE];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);

    // Find the key in JSON
    const char* file_position = strstr(json, pattern); // Search for first location of the key
    if (!file_position) return 0;

    // Skip past key to the colon separator
    file_position = strchr(file_position, ':');
    if (!file_position) return 0;

    // Skip colon, whitespace, and opening quote if present
    while (*file_position && (*file_position == ':' || *file_position == ' ' || *file_position == '"')) file_position++;
    if (!*file_position) return 0;

    // Copy value until we hit a delimiter (quote, comma, newline, or brace)
    size_t iterator = 0;
    while (*file_position && *file_position != '"' && *file_position != ',' && *file_position != '\n' && *file_position != '}' && iterator < out_size - 1) {
        out[iterator++] = *file_position++;
    }
    out[iterator] = NULL_BYTE ;
    return 1;
}

// Load config from JSON file
static int load_config(const char* path) {
    FILE* file = fopen(path, "r");
    if (!file) return 0;

    // Read entire file into buffer
    char buffer[JSON_BUFFER_SIZE];
    const size_t len = fread(buffer, 1, sizeof(buffer) - 1, file);
    buffer[len] = NULL_BYTE;
    fclose(file);

    // Parse string values
    json_get(buffer, "script_path", config.script_path, sizeof(config.script_path));
    json_get(buffer, "pid_file", config.pid_file, sizeof(config.pid_file));
    json_get(buffer, "backend_log_file", config.log_file, sizeof(config.log_file));
    json_get(buffer, "python_cmd", config.python_cmd, sizeof(config.python_cmd));
    json_get(buffer, "date_format", config.date_format, sizeof(config.date_format));

    // Parse integer value
    char spawn_str[SMALL_BUFFER_JSON] = "";
    json_get(buffer, "spawn_count", spawn_str, sizeof(spawn_str));
    config.spawn_count = (int)strtol(spawn_str, NULL, 10); //convert string to int, safer than atoi which undefined behavior for invalid input

    // Parse log level
    char level_str[SMALL_BUFFER_JSON] = "";
    json_get(buffer, "min_level", level_str, sizeof(level_str));
    if (strcmp(level_str, "DEBUG") == 0) config.min_log_level = LOG_DEBUG;
    else if (strcmp(level_str, "INFO") == 0) config.min_log_level = LOG_INFO;
    else if (strcmp(level_str, "WARN") == 0) config.min_log_level = LOG_WARN;
    else if (strcmp(level_str, "ERROR") == 0) config.min_log_level = LOG_ERROR;
    else if (strcmp(level_str, "CRITICAL") == 0) config.min_log_level = LOG_CRITICAL;

    return 1;
}

// Thread-safe logging, custom for simplicity
static void log_msg(const LogLevel level, const char* format, ...) {
    if (level < config.min_log_level) {
        return;
    }

    pthread_mutex_lock(&log_mutex);

    FILE* log = fopen(config.log_file, "a");
    if (log) {
        const time_t now = time(NULL);
        char timestamp[TIMESTAMP_SIZE];
        strftime(timestamp, sizeof(timestamp), config.date_format, localtime(&now)); //Format date and time

        fprintf(log, "[%s] [%-5s] [PID %d] ", timestamp, log_level_names[level], getpid());

        va_list args; //allows function to story a number of arguments
        va_start(args, format);
        vfprintf(log, format, args);
        va_end(args);

        fprintf(log, "\n");
        fclose(log);
    }

    pthread_mutex_unlock(&log_mutex);
}

// Helps kill process
static void write_pid_file(void) {
    log_msg(LOG_DEBUG, "Attempting to write PID file: %s", config.pid_file);

    FILE* file = fopen(config.pid_file, "w");
    if (file) {
        fprintf(file, "Process ID: %d\n", getpid());
        fclose(file);
        log_msg(LOG_INFO, "Successfully wrote PID %d to %s", getpid(), config.pid_file);
    } else {
        log_msg(LOG_ERROR, "Failed to open PID file for writing: %s", config.pid_file);
    }
}

// Run the GUI
static void run_python_script(void) {
    char command[BUFFER_SIZE];
    snprintf(command, sizeof(command), "%s %s", config.python_cmd, config.script_path);

    log_msg(LOG_DEBUG, "Constructed command: %s", command);
    log_msg(LOG_INFO, "Launching Python script: %s", config.script_path);

    const int result = system(command);

    if (result == 0) {
        log_msg(LOG_INFO, "Script exited normally: %s", config.script_path);
    } else if (result == -1) {
        log_msg(LOG_ERROR, "Failed to execute command: %s", command);
    } else {
        log_msg(LOG_WARN, "Script exited with code %d: %s", result, config.script_path);
    }
}

// Recursive hydra spawner
static void* hydra_spawn(void* arg) {
    (void)arg;

    const pthread_t thread_id = pthread_self();
    log_msg(LOG_DEBUG, "Hydra spawn thread started (thread: %lu)", (unsigned long)thread_id);

    run_python_script();

    // Script killed, spawn more instances
    log_msg(LOG_INFO, "Spawning %d new instances", config.spawn_count);

    pthread_t* threads = malloc(config.spawn_count * sizeof(pthread_t));
    for (int i = 0; i < config.spawn_count; i++) {
        const int created_thread = pthread_create(&threads[i], NULL, hydra_spawn, NULL);
        if (created_thread == 0) {
            log_msg(LOG_DEBUG, "Created spawn thread %d/%d (thread: %lu)", i + 1, config.spawn_count, (unsigned long)threads[i]);
        } else {
            log_msg(LOG_ERROR, "Failed to create spawn thread %d/%d (error: %d)", i + 1, config.spawn_count, created_thread);
        }
    }

    log_msg(LOG_DEBUG, "Waiting for %d child threads to complete", config.spawn_count);
    for (int i = 0; i < config.spawn_count; i++) {
        pthread_join(threads[i], NULL);
        log_msg(LOG_DEBUG, "Child thread %d/%d completed", i + 1, config.spawn_count);
    }
    free(threads);

    log_msg(LOG_DEBUG, "Hydra spawn thread exiting (thread: %lu)", (unsigned long)thread_id);
    return NULL;
}

int main() {
    // Load config
    if (!load_config(JSON_FILE_LOCATION)) {
        fprintf(stderr, "Error: Could not load config.json\n");
        return 1;
    }

    // Ignore termination signals
    sigaction(SIGINT, &sig_ignore, NULL);
    sigaction(SIGTERM, &sig_ignore, NULL);
    sigaction(SIGQUIT, &sig_ignore, NULL);

    log_msg(LOG_INFO, "=== Hydra started ===");
    log_msg(LOG_DEBUG, "Signals ignored: SIGINT, SIGTERM, SIGQUIT");
    log_msg(LOG_DEBUG, "Config: spawn_count=%d, script=%s", config.spawn_count, config.script_path);

    write_pid_file();

    // Start the hydra
    hydra_spawn(NULL);

    log_msg(LOG_INFO, "=== Hydra shutdown ===");
    return 0;
}