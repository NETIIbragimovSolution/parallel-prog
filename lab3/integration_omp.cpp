#include <omp.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

const double A = 1.0;
const double B = 3.0;
const int REPEATS = 5;

double f(double x) {
    double denom = 2.0 + 3.0 * x;
    return (1.0 + x) / (denom * denom);
}

double exact_integral() {
    auto F = [](double x) {
        double u = 2.0 + 3.0 * x;
        return (std::log(u) - 1.0 / u) / 9.0;
    };
    return F(B) - F(A);
}

// Метод левых прямоугольников. Единственное отличие от последовательной
// программы ЛР1 — директива OpenMP перед циклом.
double run_omp(long long n, int threads, double& result) {
    double h = (B - A) / static_cast<double>(n);
    double sum = 0.0;

    double t0 = omp_get_wtime();
#pragma omp parallel for num_threads(threads) reduction(+ : sum)
    for (long long i = 0; i < n; ++i) {
        sum += f(A + i * h);
    }
    double t1 = omp_get_wtime();

    result = sum * h;
    return t1 - t0;
}

double median_time(long long n, int threads, double& result) {
    std::vector<double> times(REPEATS);
    for (int r = 0; r < REPEATS; ++r) times[r] = run_omp(n, threads, result);
    std::sort(times.begin(), times.end());
    return times[REPEATS / 2];
}

template <typename T>
T read_positive(const std::string& prompt) {
    while (true) {
        std::cout << prompt;
        T value;
        if (std::cin >> value && value > 0) return value;
        if (std::cin.eof()) throw std::runtime_error("ввод завершён до получения корректного значения");
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "Ошибка: нужно целое число больше 0.\n";
    }
}

int run() {
    std::cout << "Лабораторная работа 3: интегрирование методом левых прямоугольников (OpenMP)\n";
    std::cout << "f(x) = (1+x)/(2+3x)^2, интервал [" << A << "; " << B << "]\n";
    std::cout << "Доступно процессоров: " << omp_get_num_procs() << "\n\n";

    long long n = read_positive<long long>("Введите количество разбиений n: ");
    int main_threads = read_positive<int>("Введите количество потоков для основного вычисления: ");
    int max_threads = read_positive<int>("Введите максимальное количество потоков для тестирования: ");

    double warmup;
    run_omp(n, 1, warmup);
    run_omp(n, max_threads, warmup);

    std::cout << std::fixed;
    std::cout << "\n=== Тестирование (медиана по " << REPEATS << " запускам) ===\n";
    std::cout << "  Потоки      Время, с       Результат   Ускорение   Эффективность\n";
    double base_time = 0.0;
    for (int t = 1; t <= max_threads; ++t) {
        double result;
        double time_sec = median_time(n, t, result);
        if (t == 1) base_time = time_sec;
        double speedup = base_time / time_sec;
        std::cout << std::setw(8) << t << std::setw(14) << std::setprecision(6) << time_sec << std::setw(16)
                  << std::setprecision(9) << result << std::setw(12) << std::setprecision(3) << speedup
                  << std::setw(14) << std::setprecision(1) << speedup / t * 100.0 << " %\n";
    }

    double result_1, result_main;
    double time_1 = median_time(n, 1, result_1);
    double time_main = median_time(n, main_threads, result_main);
    double speedup = time_1 / time_main;

    std::cout << "\n=== Основное вычисление ===\n";
    std::cout << "  1 поток:            время = " << std::setprecision(6) << time_1
              << " с, результат = " << std::setprecision(9) << result_1 << "\n";
    std::cout << "  " << main_threads << " поток(ов):        время = " << std::setprecision(6) << time_main
              << " с, результат = " << std::setprecision(9) << result_main << "\n";
    std::cout << std::setprecision(3);
    std::cout << "  Фактическое ускорение:      " << speedup << "\n";
    std::cout << "  Идеальное ускорение (= N):  " << main_threads << "\n";
    std::cout << "  Эффективность отн. идеала:  " << std::setprecision(1) << speedup / main_threads * 100.0 << " %\n";

    double exact = exact_integral();
    double error = std::fabs(result_main - exact);
    std::cout << std::setprecision(9);
    std::cout << "\n=== Точность ===\n";
    std::cout << "Точное значение интеграла: " << exact << "\n";
    std::cout << "Погрешность при n = " << n << ": " << std::scientific << std::setprecision(3) << error << "\n";
    std::cout << "Точность 1e-6 достигнута: " << (error < 1e-6 ? "да" : "нет") << "\n";
    return 0;
}

int main() {
    try {
        return run();
    } catch (const std::exception& e) {
        std::cerr << "\nОшибка: " << e.what() << "\n";
        return 1;
    }
}
