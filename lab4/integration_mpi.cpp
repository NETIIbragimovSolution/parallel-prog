#include <mpi.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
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

// msg = {левая граница, правая граница, число шагов}
void send_bounds(long long n, int size, double own[3]) {
    double h = (B - A) / static_cast<double>(n);
    long long base = n / size;
    long long rest = n % size;
    long long start = 0;
    for (int p = 0; p < size; ++p) {
        long long len = base + (p < rest ? 1 : 0);
        double msg[3] = {A + start * h, A + (start + len) * h, static_cast<double>(len)};
        if (p == 0)
            std::copy(msg, msg + 3, own);
        else
            MPI_Send(msg, 3, MPI_DOUBLE, p, 0, MPI_COMM_WORLD);
        start += len;
    }
}

double local_integral(const double bounds[3]) {
    long long steps = static_cast<long long>(bounds[2]);
    if (steps == 0) return 0.0;
    double h = (bounds[1] - bounds[0]) / static_cast<double>(steps);
    double sum = 0.0;
    for (long long i = 0; i < steps; ++i) {
        sum += f(bounds[0] + (i + 0.5) * h);
    }
    return sum * h;
}

double run_mpi(long long n, int rank, int size, double& result) {
    MPI_Barrier(MPI_COMM_WORLD);
    double t0 = MPI_Wtime();

    double bounds[3];
    if (rank == 0)
        send_bounds(n, size, bounds);
    else
        MPI_Recv(bounds, 3, MPI_DOUBLE, 0, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE);

    double local = local_integral(bounds);

    std::vector<double> parts(size);
    MPI_Gather(&local, 1, MPI_DOUBLE, parts.data(), 1, MPI_DOUBLE, 0, MPI_COMM_WORLD);

    if (rank == 0) {
        result = 0.0;
        for (double p : parts) result += p;
    }
    double t1 = MPI_Wtime();
    return t1 - t0;
}

long long read_n(int argc, char* argv[]) {
    if (argc > 1) return std::atoll(argv[1]);
    std::cout << "Введите количество разбиений n: " << std::flush;
    long long n = 0;
    std::cin >> n;
    return n;
}

int main(int argc, char* argv[]) {
    MPI_Init(&argc, &argv);
    int rank, size;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    long long n = 0;
    if (rank == 0) {
        std::cout << "Лабораторная работа 4: интегрирование методом средних прямоугольников (MPI)\n";
        std::cout << "f(x) = (1+x)/(2+3x)^2, интервал [" << A << "; " << B << "]\n";
        std::cout << "Процессов: " << size << "\n";
        n = read_n(argc, argv);
        if (n <= 0) {
            std::cerr << "Ошибка: n должно быть целым числом больше 0\n";
            MPI_Abort(MPI_COMM_WORLD, 1);
        }
    }

    double result = 0.0;
    std::vector<double> times(REPEATS);
    for (int r = 0; r < REPEATS; ++r) times[r] = run_mpi(n, rank, size, result);
    std::sort(times.begin(), times.end());

    if (rank == 0) {
        double exact = exact_integral();
        std::cout << std::fixed << std::setprecision(9);
        std::cout << "\nn = " << n << "\n";
        std::cout << "Значение интеграла:  " << result << "\n";
        std::cout << "Точное значение:     " << exact << "\n";
        std::cout << "Погрешность:         " << std::scientific << std::setprecision(3)
                  << std::fabs(result - exact) << "\n";
        std::cout << std::fixed << std::setprecision(6);
        std::cout << "Время (медиана по " << REPEATS << " запускам): " << times[REPEATS / 2] << " с\n";
    }

    MPI_Finalize();
    return 0;
}
