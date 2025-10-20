#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

using namespace std;
using filesystem::path;

path operator""_p(const char* data, std::size_t sz) {
    return path(data, data + sz);
}

void PrintError(const string& included_file_name, const path& in_file, int line_number) {
    cout << "unknown include file " << included_file_name << " at file " << in_file.string() << " at line " << line_number << "\n";
}

bool InternalPreprocess(const path& in_file, const vector<path>& include_directories, ostream& out_stream) {
    ifstream in(in_file);

    string line;
    int line_number = 0;

    static regex first(R"/(\s*#\s*include\s*"([^"]*)")/");
    static regex second(R"/(\s*#\s*include\s*<([^>]*)>)/");
    smatch m;

    while (getline(in, line)) {
        ++line_number;

        ostringstream line_buffer;
        bool is_include = false;
        path included_path;
        string included_file_name;

        if (regex_match(line, m, first)) {
            included_file_name = m[1].str();
            is_include = true;
            bool file_found = false;

            //Поиск относительно текущего файла
            included_path = in_file.parent_path() / included_file_name;
            if (filesystem::exists(included_path)) {
                file_found = true;
            }
            else {
                //Поиск по include_directories
                for (const auto& p : include_directories) {
                    included_path = p / included_file_name;
                    if (filesystem::exists(included_path)) {
                        file_found = true;
                        break;
                    }
                }
            }

            if (file_found) {
                // Рекурсивный вызов, пишем во временный буфер
                ostringstream included_content;
                if (!InternalPreprocess(included_path, include_directories, included_content)) {
                    return false; // Ошибка найдена внутри включенного файла
                }
                line_buffer << included_content.str();
            }
            else {
                PrintError(included_file_name, in_file, line_number);
                return false;
            }
        }
        else if (regex_match(line, m, second)) {
            included_file_name = m[1].str();
            is_include = true;
            bool file_found = false;

            // Поиск только по include_directories
            for (const auto& p : include_directories) {
                included_path = p / included_file_name;
                if (filesystem::exists(included_path)) {
                    file_found = true;
                    break;
                }
            }

            if (file_found) {
                ostringstream included_content;
                if (!InternalPreprocess(included_path, include_directories, included_content)) {
                    return false;
                }
                line_buffer << included_content.str();
            }
            else {
                PrintError(included_file_name, in_file, line_number);
                return false;
            }
        }

        // Записываем в out_stream только если нет ошибки.
        if (is_include) {
            out_stream << line_buffer.str();
        }

        else {
            // Строка, которая не является include-директивой
            out_stream << line << "\n";
        }
    }

    return true;
}

bool Preprocess(const path& in_file, const path& out_file, const vector<path>& include_directories) {
    ifstream in(in_file);
    if (!in.is_open()) {
        return false;
    }
    in.close();
    ofstream out(out_file, ios::out);
    if (!out.is_open()) {
        return false;
    }
    ostringstream output_buffer;

    if (!InternalPreprocess(in_file, include_directories, output_buffer)) {
        ofstream out(out_file, ios::out);
        if (out.is_open()) {
            out << output_buffer.str();
        }
        return false;
    }

    out << output_buffer.str();
    return true;
}

string GetFileContents(string file) {
    ifstream stream(file);

    // конструируем string по двум итераторам
    return { (istreambuf_iterator<char>(stream)), istreambuf_iterator<char>() };
}

void Test() {
    error_code err;
    filesystem::remove_all("sources"_p, err);
    filesystem::create_directories("sources"_p / "include2"_p / "lib"_p, err);
    filesystem::create_directories("sources"_p / "include1"_p, err);
    filesystem::create_directories("sources"_p / "dir1"_p / "subdir"_p, err);

    {
        ofstream file("sources/a.cpp");
        file << "// this comment before include\n"
            "#include \"dir1/b.h\"\n"
            "// text between b.h and c.h\n"
            "#include \"dir1/d.h\"\n"
            "\n"
            "int SayHello() {\n"
            "    cout << \"hello, world!\" << endl;\n"
            "#   include<dummy.txt>\n"
            "}\n"s;
    }
    {
        ofstream file("sources/dir1/b.h");
        file << "// text from b.h before include\n"
            "#include \"subdir/c.h\"\n"
            "// text from b.h after include"s;
    }
    {
        ofstream file("sources/dir1/subdir/c.h");
        file << "// text from c.h before include\n"
            "#include <std1.h>\n"
            "// text from c.h after include\n"s;
    }
    {
        ofstream file("sources/dir1/d.h");
        file << "// text from d.h before include\n"
            "#include \"lib/std2.h\"\n"
            "// text from d.h after include\n"s;
    }
    {
        ofstream file("sources/include1/std1.h");
        file << "// std1\n"s;
    }
    {
        ofstream file("sources/include2/lib/std2.h");
        file << "// std2\n"s;
    }

    assert((!Preprocess("sources"_p / "a.cpp"_p, "sources"_p / "a.in"_p,
        { "sources"_p / "include1"_p,"sources"_p / "include2"_p })));

    ostringstream test_out;
    test_out << "// this comment before include\n"
        "// text from b.h before include\n"
        "// text from c.h before include\n"
        "// std1\n"
        "// text from c.h after include\n"
        "// text from b.h after include\n"
        "// text between b.h and c.h\n"
        "// text from d.h before include\n"
        "// std2\n"
        "// text from d.h after include\n"
        "\n"
        "int SayHello() {\n"
        "    cout << \"hello, world!\" << endl;\n"s;

    assert(GetFileContents("sources/a.in"s) == test_out.str());
}

int main() {
    Test();
}