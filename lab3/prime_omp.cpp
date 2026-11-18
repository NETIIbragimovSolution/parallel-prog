#include <omp.h>

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <queue>
#include <string>
#include <vector>
using namespace std;

const int WORKERS = 3;
const size_t QUEUE_MAX = 3;
const size_t BATCH = 10;
const int POLL_MS = 1;  // пауза между проверками условия при ожидании

struct Scenario {
    string name;
    int manager_ms;
    int worker_ms[WORKERS];
    double us_per_division;
    int write_ms;
};

const Scenario SCENARIOS[] = {
    {"Разная скорость управляющего и исполнителей", 10, {100, 200, 400}, 0, 0},
    {"Зависимость от сложности задачи", 10, {10, 10, 10}, 0.5, 0},
    {"Пакетная запись в файл по 10 результатов", 5, {40, 40, 40}, 0, 300},
};

struct Task {
    int id;
    long long n;
};

queue<Task> tasks;
bool closed = false;
omp_lock_t queue_lock;
omp_lock_t file_lock;
ofstream result_file;
int solved[WORKERS];
Scenario sc;
double start;

// Задержка (имитация работы и шаг опроса) только средствами OpenMP: ждём по omp_get_wtime().
void pause_ms(double ms) {
    double until = omp_get_wtime() + ms / 1000.0;
    while (omp_get_wtime() < until) {
    }
}

void log(const string& who, const string& msg) {
    long long t = (long long)((omp_get_wtime() - start) * 1000);
#pragma omp critical(console)
    cout << "[" << setw(5) << t << " мс] " << who << ": " << msg << "\n";
}

bool is_prime(long long n, long long& divisions) {
    divisions = 0;
    if (n < 2) return false;
    for (long long d = 2; d < n; ++d) {
        ++divisions;
        if (n % d == 0) return false;
    }
    return true;
}

void write_batch(const string& who, vector<string>& buffer) {
    if (!omp_test_lock(&file_lock)) {
        log(who, "файл занят, ждёт");
        omp_set_lock(&file_lock);
    }
    log(who, "пишет порцию из " + to_string(buffer.size()) + " результатов");
    pause_ms(sc.write_ms);
    for (const string& line : buffer) result_file << line << "\n";
    omp_unset_lock(&file_lock);
    buffer.clear();
}

// Взять задачу из очереди. false — очередь закрыта и пуста, работы больше нет.
bool take_task(Task& t) {
    while (true) {
        omp_set_lock(&queue_lock);
        bool got = !tasks.empty();
        bool finished = !got && closed;
        if (got) {
            t = tasks.front();
            tasks.pop();
        }
        omp_unset_lock(&queue_lock);
        if (got) return true;
        if (finished) return false;
        pause_ms(POLL_MS);
    }
}

// Положить задачу в очередь, дождавшись свободного места.
void put_task(const Task& t) {
    bool reported = false;
    while (true) {
        omp_set_lock(&queue_lock);
        bool has_room = tasks.size() < QUEUE_MAX;
        if (has_room) tasks.push(t);
        omp_unset_lock(&queue_lock);
        if (has_room) return;
        if (!reported) {
            log("Управляющий", "очередь полна, ждёт");
            reported = true;
        }
        pause_ms(POLL_MS);
    }
}

void worker(int id) {
    string me = "Исполнитель " + to_string(id);
    vector<string> buffer;
    Task t;

    while (take_task(t)) {
        long long divisions;
        bool prime = is_prime(t.n, divisions);
        pause_ms(sc.worker_ms[id - 1] + divisions * sc.us_per_division / 1000.0);
        solved[id - 1]++;

        string answer = prime ? "простое" : "составное";
        buffer.push_back("задача " + to_string(t.id) + ": " + to_string(t.n) + " — " + answer +
                         " (исполнитель " + to_string(id) + ")");
        log(me, to_string(t.n) + " — " + answer + ", делений " + to_string(divisions) + ", в буфере " +
                    to_string(buffer.size()) + "/" + to_string(BATCH));

        if (buffer.size() == BATCH) write_batch(me, buffer);
    }

    if (!buffer.empty()) write_batch(me, buffer);
    log(me, "завершает работу");
}

void manager() {
    ifstream in("input.txt");
    long long n;
    int id = 0;
    while (in >> n) {
        pause_ms(sc.manager_ms);
        put_task({++id, n});
    }

    omp_set_lock(&queue_lock);
    closed = true;
    omp_unset_lock(&queue_lock);
    log("Управляющий", "задачи кончились, очередь закрыта, ждёт исполнителей");
}

void run_scenario(int k) {
    sc = SCENARIOS[k - 1];
    closed = false;
    fill(begin(solved), end(solved), 0);
    filesystem::create_directories("output");
    result_file.open("output/results_" + to_string(k) + ".txt");
    start = omp_get_wtime();
    cout << "\n=== Сценарий " << k << ": " << sc.name << " ===\n";

    // Поток 0 — управляющий, потоки 1..WORKERS — исполнители.
    // Неявный барьер в конце области заменяет join().
#pragma omp parallel num_threads(WORKERS + 1)
    {
        int tid = omp_get_thread_num();
        if (tid == 0)
            manager();
        else
            worker(tid);
    }

    result_file.close();
    log("Управляющий", "все исполнители завершены");
    for (int i = 0; i < WORKERS; ++i) cout << "Исполнитель " << i + 1 << " решил задач: " << solved[i] << "\n";
}

int main(int argc, char* argv[]) {
    omp_set_dynamic(0);  // гарантировать ровно WORKERS + 1 поток
    omp_init_lock(&queue_lock);
    omp_init_lock(&file_lock);

    int k = argc > 1 ? stoi(argv[1]) : 0;
    for (int i = 1; i <= 3; ++i)
        if (k == 0 || k == i) run_scenario(i);

    omp_destroy_lock(&queue_lock);
    omp_destroy_lock(&file_lock);
}
