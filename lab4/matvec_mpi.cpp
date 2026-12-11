#include <mpi.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <random>
#include <vector>

const int REPEATS = 5;
const int PRINT_LIMIT = 20;

// Двумерный массив с непрерывным хранением (нужно для производных типов MPI)
double** alloc_matrix(int rows, int cols) {
    double** a = new double*[rows];
    a[0] = new double[static_cast<size_t>(rows) * cols]();
    for (int i = 1; i < rows; ++i) a[i] = a[0] + static_cast<size_t>(i) * cols;
    return a;
}

void free_matrix(double** a) {
    delete[] a[0];
    delete[] a;
}

// Матрица и вектор дополняются нулями до размеров, кратных решётке
void fill(double** a, double* x, int n, bool ones) {
    std::mt19937 gen(42);
    std::uniform_real_distribution<double> dist(-1.0, 1.0);
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) a[i][j] = ones ? 1.0 : dist(gen);
    for (int j = 0; j < n; ++j) x[j] = ones ? 1.0 : dist(gen);
}

struct Grid {
    int rows, cols;      // размеры решётки процессов
    int row, col;        // координаты процесса
    MPI_Comm cart, row_comm, col_comm;
};

Grid make_grid(int size) {
    Grid g;
    int dims[2] = {0, 0}, periods[2] = {0, 0}, coords[2];
    MPI_Dims_create(size, 2, dims);
    MPI_Cart_create(MPI_COMM_WORLD, 2, dims, periods, 0, &g.cart);
    int rank;
    MPI_Comm_rank(g.cart, &rank);
    MPI_Cart_coords(g.cart, rank, 2, coords);
    g.rows = dims[0];
    g.cols = dims[1];
    g.row = coords[0];
    g.col = coords[1];
    int keep_row[2] = {0, 1}, keep_col[2] = {1, 0};
    MPI_Cart_sub(g.cart, keep_row, &g.row_comm);
    MPI_Cart_sub(g.cart, keep_col, &g.col_comm);
    return g;
}

void free_grid(Grid& g) {
    MPI_Comm_free(&g.row_comm);
    MPI_Comm_free(&g.col_comm);
    MPI_Comm_free(&g.cart);
}

// Возвращает время всего алгоритма; t_comp — максимальное время умножения блока
double run_mpi(double** a, double* x, double* y, int np, int nq, const Grid& g,
               int rank, int size, double& t_comp) {
    int rb = np / g.rows;  // строк в блоке
    int cb = nq / g.cols;  // столбцов в блоке

    MPI_Barrier(MPI_COMM_WORLD);
    double t0 = MPI_Wtime();

    // Рассылка блоков матрицы: тип "блок rb x cb в матрице шириной nq"
    MPI_Datatype block, block_r;
    MPI_Type_vector(rb, cb, nq, MPI_DOUBLE, &block);
    MPI_Type_create_resized(block, 0, sizeof(double), &block_r);
    MPI_Type_commit(&block_r);

    std::vector<int> counts, displs;
    if (rank == 0) {
        counts.assign(size, 1);
        displs.resize(size);
        for (int p = 0; p < size; ++p) {
            int c[2];
            MPI_Cart_coords(g.cart, p, 2, c);
            displs[p] = c[0] * rb * nq + c[1] * cb;
        }
    }
    std::vector<double> a_loc(static_cast<size_t>(rb) * cb);
    MPI_Scatterv(rank == 0 ? a[0] : nullptr, counts.data(), displs.data(), block_r,
                 a_loc.data(), rb * cb, MPI_DOUBLE, 0, MPI_COMM_WORLD);

    // Рассылка частей вектора: по первой строке решётки, затем по столбцам
    MPI_Datatype part;
    MPI_Type_contiguous(cb, MPI_DOUBLE, &part);
    MPI_Type_commit(&part);

    std::vector<double> x_loc(cb);
    if (g.row == 0) MPI_Scatter(x, 1, part, x_loc.data(), 1, part, 0, g.row_comm);
    MPI_Bcast(x_loc.data(), 1, part, 0, g.col_comm);

    double tc0 = MPI_Wtime();
    std::vector<double> y_loc(rb, 0.0);
    for (int i = 0; i < rb; ++i) {
        const double* ai = &a_loc[static_cast<size_t>(i) * cb];
        double s = 0.0;
        for (int j = 0; j < cb; ++j) s += ai[j] * x_loc[j];
        y_loc[i] = s;
    }
    double tc = MPI_Wtime() - tc0;

    // Сборка: каждый процесс шлёт частичную сумму процессу 0, он суммирует
    if (rank == 0) {
        std::fill(y, y + np, 0.0);
        std::copy(y_loc.begin(), y_loc.end(), y);
        std::vector<double> buf(rb);
        for (int p = 1; p < size; ++p) {
            MPI_Recv(buf.data(), rb, MPI_DOUBLE, p, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
            int r = p / g.cols;  // строка решётки отправителя
            for (int i = 0; i < rb; ++i) y[r * rb + i] += buf[i];
        }
    } else {
        MPI_Send(y_loc.data(), rb, MPI_DOUBLE, 0, 0, MPI_COMM_WORLD);
    }

    double t1 = MPI_Wtime();
    MPI_Type_free(&block_r);
    MPI_Type_free(&block);
    MPI_Type_free(&part);
    MPI_Reduce(&tc, &t_comp, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
    return t1 - t0;
}

double max_error(double** a, double* x, double* y, int n) {
    double err = 0.0;
    for (int i = 0; i < n; ++i) {
        double s = 0.0;
        for (int j = 0; j < n; ++j) s += a[i][j] * x[j];
        err = std::max(err, std::fabs(s - y[i]));
    }
    return err;
}

int main(int argc, char* argv[]) {
    MPI_Init(&argc, &argv);
    int rank, size;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    int n = 0, ones = 0;
    if (rank == 0) {
        std::cout << "Лабораторная работа 4: умножение матрицы на вектор, блочное разделение (MPI)\n";
        if (argc > 1) {
            n = std::atoi(argv[1]);
            ones = argc > 2 && std::strcmp(argv[2], "ones") == 0;
        } else {
            std::cout << "Введите размерность n: " << std::flush;
            std::cin >> n;
            std::cout << "Заполнить единицами? (1 - да, 0 - случайно): " << std::flush;
            std::cin >> ones;
        }
        if (n <= 0) {
            std::cerr << "Ошибка: n должно быть целым числом больше 0\n";
            MPI_Abort(MPI_COMM_WORLD, 1);
        }
    }
    MPI_Bcast(&n, 1, MPI_INT, 0, MPI_COMM_WORLD);

    Grid g = make_grid(size);
    int np = (n + g.rows - 1) / g.rows * g.rows;
    int nq = (n + g.cols - 1) / g.cols * g.cols;

    double** a = nullptr;
    std::vector<double> x, y;
    if (rank == 0) {
        a = alloc_matrix(np, nq);
        x.assign(nq, 0.0);
        y.assign(np, 0.0);
        fill(a, x.data(), n, ones);
    }

    std::vector<double> times(REPEATS), comp(REPEATS);
    for (int r = 0; r < REPEATS; ++r)
        times[r] = run_mpi(a, x.data(), y.data(), np, nq, g, rank, size, comp[r]);
    std::sort(times.begin(), times.end());
    std::sort(comp.begin(), comp.end());

    if (rank == 0) {
        std::cout << "Процессов: " << size << ", решётка " << g.rows << " x " << g.cols << "\n";
        std::cout << "n = " << n << ", заполнение: " << (ones ? "единицы" : "случайное") << "\n";
        if (n <= PRINT_LIMIT) {
            std::cout << "Результат y = A*x:\n";
            std::cout << std::fixed << std::setprecision(4);
            for (int i = 0; i < n; ++i) std::cout << y[i] << (i + 1 < n ? " " : "\n");
        }
        std::cout << std::scientific << std::setprecision(3);
        std::cout << "Макс. отклонение от последовательного расчёта: "
                  << max_error(a, x.data(), y.data(), n) << "\n";
        std::cout << std::fixed << std::setprecision(6);
        std::cout << "Время (медиана по " << REPEATS << " запускам): " << times[REPEATS / 2] << " с\n";
        std::cout << "  из них умножение блоков: " << comp[REPEATS / 2] << " с\n";
        free_matrix(a);
    }

    free_grid(g);
    MPI_Finalize();
    return 0;
}
