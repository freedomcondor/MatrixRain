#include<iostream>
#include<cmath>
#include <unistd.h> // for usleep in Unix
#include <chrono>   // for time, and for random seed
#include <vector>
#include <termios.h> // for terminal control
#include <fcntl.h>   // for fcntl
#include <signal.h>
#include <string>
#include <poll.h>   // <-- 新增：用于非阻塞检查 stdin
#include <algorithm> // <-- 新增：用于 min/max
using namespace std;

int loc_print(int row, int col, char ch, int level);

// ---------- window ----------------

// 新增：用于控制 loc_print 是否忽略 windows 覆盖检测
bool g_force_window_draw = false;

class Window {
	// 使用 row/col 坐标系：posX 为列（从 1 开始），posY 为行（从 1 开始）
	public:
	int height;
	int width;
	int posX;
	int posY;
	string content; // 新增：窗口内部要显示的字符，'\0' 表示无

	Window(int h = 3, int w = 10, int x = 1, int y = 1)
		: height(h), width(w), posX(x), posY(y), content("") {
		for (int i = 0; i < h; ++i)
			for (int j = 0; j < w; ++j)
				loc_print(y + i, x + j, ' ', 0);
	}
	
	void clean() {
		// 强制绘制模式，确保能擦除自身区域
		bool prev = g_force_window_draw;
		g_force_window_draw = true;
		// 擦除整个窗口（包括边框与内容）
		for (int r = posY; r < posY + height; ++r) {
			for (int c = posX; c < posX + width; ++c) {
				loc_print(r, c, ' ', 0);
			}
		}
		g_force_window_draw = prev;
	}

	// draw border: horizontal with '=', vertical with '|', 并显示 content（如果有）
	void draw()
	{
		int level = 3;
		// top and bottom
		for (int c = 0; c < width; ++c) {
			int col = posX + c;
			loc_print(posY, col, ' ', level);                     // top
			loc_print(posY + height - 1, col, ' ', level);        // bottom
		}
		for (int c = 1; c < width-1; ++c) {
			int col = posX + c;
			loc_print(posY + 1, col, '=', level);                     // top
			loc_print(posY + height - 2, col, '=', level);        // bottom
		}
		// left and right (between top and bottom)
		for (int r = 0; r < height; ++r) {
			int row = posY + r;
			loc_print(row, posX, ' ', level);                     // left
			loc_print(row, posX + width - 1, ' ', level);         // right
		}
		for (int r = 1; r < height - 1; ++r) {
			int row = posY + r;
			loc_print(row, posX + 1, '|', level);                     // left
			loc_print(row, posX + width - 2, '|', level);         // right
		}
		// 内容：居中显示单个字符
		int row = posY + (height - 1) / 2;
		int col = posX + (width) / 2 - content.size() / 2;
		for (int i = 0; i < content.size(); ++i)
			loc_print(row, col + i, content[i], level);
	}

	void setContent(string str) { content = str; }
};

// 全局 windows 向量（已存在于文件中）
std::vector<Window> windows;

// 原型，定义在 Window 类之后
bool is_covered_by_window(int row, int col);

// 定义：检查指定行列是否被任一窗口覆盖（包含边框区域）
bool is_covered_by_window(int row, int col)
{
	for (const auto &w : windows) {
		// 窗口覆盖区域是从 posY .. posY+height-1（行），posX .. posX+width-1（列）
		if (row >= w.posY && row <= (w.posY + w.height - 1) &&
			col >= w.posX && col <= (w.posX + w.width - 1)) {
			return true;
		}
	}
	return false;
}

// ---------- terminal cursor and screen ----------------
int clear_screen()
{
	cout << "\033[2J";
	return 0;
}

int loc_print(int row, int col, char ch, int level)
{
	// 如果当前不是强制绘制窗口，并且该位置被某个窗口覆盖，则不绘制
	if (!g_force_window_draw && is_covered_by_window(row, col))
		return 0;

	switch (level) {
		/*
		case 0 : cout << "\033[1;37m"; break;  // high light white
		case 1 : cout << "\033[0;37m"; break;  // white
		case 2 : cout << "\033[1m"; break;     // high light green
		case 3 : cout << "\033[1m"; break;     // high light green
		case 4 : cout << "\033[1m"; break;     // high light green
		default: cout << "\033[0m"; break;
		*/

		case 0 : cout << "\033[1;37m"; break;  // high light white
		case 1 : cout << "\033[0;37m"; break;  // white
		case 2 : cout << "\033[1m"; break;     // high light green
		case 3 : cout << "\033[0m"; break;     // green
		case 4 : cout << "\033[1;32m"; break;  // high light dark green
		default: cout << "\033[0;32m"; break;  // dark green
	}
	cout << "\033[" << row << ";" << col << "H" << ch;
	return 0;
}

// ---------- line stream ----------------
class Line
{
	private:
	int screen_width, screen_height, short_limit, long_limit;
	std::vector<bool>& log;
	int col, up_row, down_row;

	int hightlight_length;
	vector<char> last_chars;
	int step_time, step_time_left; // in u second
	int short_time_limit, long_time_limit;

	int new_row(bool init)
	{
		int a = floor(rand() * 1.0 / RAND_MAX * screen_width);
		while (log[a] == true)
		{
			a = floor(rand() * 1.0 / RAND_MAX * screen_width);
		}
		col = a;
		log[a] = true;

		if (init)
			down_row = -floor(rand() * 1.0 / RAND_MAX * screen_height);
		else
			down_row = 0;

		int length = rand() * 1.0 / RAND_MAX * (long_limit - short_limit) + short_limit;
		up_row = down_row - length;

		//# step time
		step_time = short_time_limit + floor(rand() * 1.0 / RAND_MAX * (long_time_limit - short_time_limit));
		step_time_left = step_time;
		return 0;
	}
	public:
	int getTimeLeft()
	{
		return step_time_left;
	}
	Line(int _screen_width, int _screen_height, int _short_limit, int _long_limit, int _short_time_limit, int _long_time_limit, std::vector<bool>& _log):
		screen_width(_screen_width),
		screen_height(_screen_height),
		long_limit(_long_limit),
		short_limit(_short_limit),
		hightlight_length(6),
		log(_log),
		col(0),
		long_time_limit(_long_time_limit),
		short_time_limit(_short_time_limit)
	{
		last_chars.resize(hightlight_length);
	}
	int step(int past_time)
	{
		step_time_left -= past_time;
		if (step_time_left <= 0)
		{
			step_time_left = step_time;
			step();
		}
		return 0;
	}
	int step()
	{
		if (col == 0)
			new_row(true);
		if (up_row > screen_height)
			new_row(false);

		up_row++;
		down_row++;

		for (int i=hightlight_length-1; i>=0; i--)
		{
			if ((down_row-i >= 1) &&
				(down_row-i <= screen_height))
			{
				if (i == 0)
				{
					char c = rand() * 1.0 / RAND_MAX * (126 - 32) + 32;
					last_chars[0] = c;
				}
				else
					last_chars[i] = last_chars[i-1];

				loc_print(down_row-i, col, last_chars[i], i);
			}
		}

		if (up_row > 0)
		{
			loc_print(up_row, col, ' ', -1);
			log[col] = false;
		}
		return 0;
	}
	int restore(const Window& w) {
		// 如果窗口不包含本行的列，则不需要恢复
		if (col < w.posX || col > (w.posX + w.width - 1))
			return 0;

		// 计算重叠的行区间 [start, end]
		int start = up_row;
		if (start < w.posY) start = w.posY;
		int end = down_row;
		if (end > (w.posY + w.height - 1)) end = w.posY + w.height - 1;

		if (start > end)
			return 0; // 无重叠

		bool prev = g_force_window_draw;
		g_force_window_draw = true;
		// 在重叠行上用随机字符填补（使用等级 2 的显示）
		for (int r = start; r <= end; ++r) {
			char c = (char)(rand() * 1.0 / RAND_MAX * (126 - 32) + 32);
			loc_print(r, col, c, 4);
		}
		g_force_window_draw = prev;

		return 0;
	}
};

// 新增：terminal raw mode + signal handling
static struct termios g_orig_termios;
static bool g_raw_enabled = false;

// restore terminal on exit
void disable_raw_mode()
{
	if (!g_raw_enabled) return;
	tcsetattr(STDIN_FILENO, TCSAFLUSH, &g_orig_termios);
	// restore blocking flag
	int flags = fcntl(STDIN_FILENO, F_GETFL, 0);
	flags &= ~O_NONBLOCK;
	fcntl(STDIN_FILENO, F_SETFL, flags);
	g_raw_enabled = false;
}

// enable raw mode and ignore typical signals
void enable_raw_mode()
{
	if (g_raw_enabled) return;
	if (tcgetattr(STDIN_FILENO, &g_orig_termios) == -1) return;
	struct termios raw = g_orig_termios;

	// disable canonical mode, echo, and signal-generating special chars (ISIG)
	raw.c_lflag &= ~(ECHO | ICANON | ISIG);
	// disable software flow control and CR-to-NL mapping
	raw.c_iflag &= ~(IXON | IXOFF | ICRNL);
	// disable output processing
	raw.c_oflag &= ~(OPOST);
	raw.c_cc[VMIN] = 0;   // non-blocking read
	raw.c_cc[VTIME] = 0;

	tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);

	// set non-blocking file status flag
	int flags = fcntl(STDIN_FILENO, F_GETFL, 0);
	fcntl(STDIN_FILENO, F_SETFL, flags | O_NONBLOCK);

	// ignore terminal signals at process level as well (safety)
	signal(SIGINT, SIG_IGN);   // Ctrl+C
	signal(SIGTSTP, SIG_IGN);  // Ctrl+Z
	signal(SIGQUIT, SIG_IGN);  // Ctrl+\
	// register exit cleanup
	atexit(disable_raw_mode);
	g_raw_enabled = true;
}

// 新增：非阻塞读取 stdin 中所有可用字节
#include <poll.h> // 已在文件头部加入
static std::vector<char> poll_input_chars()
{
	std::vector<char> out;
	struct pollfd pfd;
	pfd.fd = STDIN_FILENO;
	pfd.events = POLLIN;
	// 非阻塞检查
	int ret = poll(&pfd, 1, 0);
	if (ret <= 0)
		return out;

	char buf[128];
	ssize_t n;
	// 读出所有可用数据（一次读取尽可能多）
	n = read(STDIN_FILENO, buf, sizeof(buf));
	if (n <= 0)
		return out;
	for (ssize_t i = 0; i < n; ++i)
		out.push_back(buf[i]);

	return out;
}

int main(int argc, char** argv)
{
	// get screen width and height from command line parameters
	int screen_width, screen_height;
	if (argc == 3)
	{
		sscanf(argv[1], "%d", &screen_width);
		sscanf(argv[2], "%d", &screen_height);
		//screen_width--;
		//screen_height--;
	}
	else
	{
		screen_width = 190;
		screen_height = 50;
	}

	clear_screen();
	// 启用 raw 模式以屏蔽 Ctrl+C 等，开始监控键盘输入
	enable_raw_mode();

	std::vector<bool> log(screen_width, false);
	log[0] = true;

	int lineNumber = screen_width / 5;
	int line_short_limit = 20;
	int line_long_limit = screen_height * 1.5;
	int steptime_short_limit = 50000;
	int steptime_long_limit = 150000;

	// get time for random seed
	using std::chrono::duration_cast;
	using std::chrono::system_clock;
	using std::chrono::milliseconds;
	auto millisec_since_epoch =
		duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
	srand(millisec_since_epoch);
	//srand(time(NULL));

	Line *line[lineNumber];
	for (int i = 0; i < lineNumber; i++)
		line[i] = new Line(screen_width, screen_height, line_short_limit, line_long_limit, steptime_short_limit, steptime_long_limit, log); // 传递 log

	string input_buffer = "";

	const std::string target = "ghjkl;";

	while (1)
	{
		// 先处理所有可用的键盘输入（非阻塞）
		auto chars = poll_input_chars();

		if (!chars.empty()) {
			for (char ch : chars) {
				if (ch == 27) { // ESC: 删除最近的 window 并清空输入缓存
					for (Window &w : windows)
						w.clean();

					for (Window &w : windows)
						for (int li = 0; li < lineNumber; ++li)
							line[li]->restore(w);

					windows.clear();
					input_buffer.clear();
				} else {
					// 普通字符：追加到 buffer（保持尾部长度为 target 长度）
					input_buffer.push_back(ch);
					if (input_buffer.size() > target.size())
						input_buffer.erase(0, input_buffer.size() - target.size());

					// 如果匹配退出序列，恢复终端并退出
					if (input_buffer == target) {
						disable_raw_mode();
						clear_screen();
						cout << "Exiting Matrix Rain..." << endl;
						// 清理 line 对象
						for (int i = 0; i < lineNumber; i++) delete line[i];
						return 0;
					}

				}
			}
		}

		if (input_buffer.size() != 0) {
			if (windows.empty()) { 
				// get middle of screen
				int middle_x = screen_width / 2;
				int middle_y = screen_height / 2;
				int window_width = 16;
				int window_height = 5;
				windows.push_back(Window(window_height, window_width, middle_x - window_width / 2, middle_y - window_height / 2));
			}
			else {
				// 显示与 input_buffer 等长的 '*' 序列
				std::string stars = std::string(input_buffer.size(), '*');
				std::string spaces = std::string(target.size() - input_buffer.size(), ' ');
				windows[0].setContent(stars + spaces);
			}
		}

		// find shortest time left
		int min_time_left = steptime_long_limit; // Initialize to maximum integer value
		for (int i = 0; i < lineNumber; i++)
			if (line[i]->getTimeLeft() < min_time_left)
				min_time_left = line[i]->getTimeLeft();

		for (int i = 0; i < lineNumber; i++)
			line[i]->step(min_time_left);

		// 每一步绘制所有窗口边框和内容（先切换到强制绘制窗口模式）
		g_force_window_draw = true;
		for (auto &w : windows)
			w.draw();
		g_force_window_draw = false;

		cout << "\033[1;1H" << endl;

		usleep(min_time_left);
	}

	return 0;
}
