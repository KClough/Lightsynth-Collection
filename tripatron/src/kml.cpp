// kml.cpp - see kml.h.
#include "kml.h"

#include <cctype>
#include <cstdlib>
#include <map>
#include <sstream>

namespace kml {
namespace {

std::string Trim(std::string s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
  size_t i = 0;
  while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
  return s.substr(i);
}

std::string Upper(std::string s) {
  for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

}  // namespace

Names ReadNames(const uint8_t* ram) {
  Names n;
  uint32_t a = kCommandNames;
  while (n.commands.size() < 200 && ram[a] >= 'A' && ram[a] <= 'Z') {
    std::string s;
    while (ram[a] != 0xFF && s.size() < 24) s += char(ram[a++]);
    ++a;
    if (s.size() < 2) break;
    n.argc.push_back(uint8_t(s.back()));
    s.pop_back();
    n.commands.push_back(Trim(s));
  }
  a = kVariableNames;
  while (n.variables.size() < 64 && ram[a] >= 'A' && ram[a] <= 'Z') {
    std::string s;
    while (ram[a] != 0xFF && s.size() < 24) s += char(ram[a++]);
    ++a;
    n.variables.push_back(Trim(s));
  }
  return n;
}

bool Compile(const std::string& text, const Names& names, int first_number, std::vector<Program>* out,
             std::string* error) {
  out->clear();
  std::map<std::string, int> command, variable, program;
  for (size_t i = 0; i < names.commands.size(); ++i) command[names.commands[i]] = int(i);
  for (size_t i = 0; i < names.variables.size(); ++i) variable[names.variables[i]] = int(i);
  // First pass: the programs' names (so "@name" can refer forward).
  {
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
      line = Trim(line.substr(0, line.find(';')));
      if (!line.empty() && line[0] == '#') program[Upper(Trim(line.substr(1)))] = first_number + int(program.size());
    }
  }
  std::istringstream in(text);
  std::string line;
  int line_no = 0;
  auto fail = [&](const std::string& what) {
    *error = "line " + std::to_string(line_no) + ": " + what;
    return false;
  };
  while (std::getline(in, line)) {
    ++line_no;
    line = Trim(line.substr(0, line.find(';')));
    if (line.empty()) continue;
    if (line[0] == '#') {
      out->push_back({Upper(Trim(line.substr(1))), {}});
      continue;
    }
    if (out->empty()) return fail("a statement before the first #program");
    const size_t space = line.find_first_of(" \t");
    const std::string cmd = Upper(line.substr(0, space));
    auto c = command.find(cmd);
    if (c == command.end()) return fail("unknown command " + cmd);
    std::vector<std::string> args;
    if (space != std::string::npos) {
      std::string rest = line.substr(space);
      std::istringstream as(rest);
      std::string arg;
      while (std::getline(as, arg, ',')) args.push_back(Upper(Trim(arg)));
    }
    if (int(args.size()) != names.argc[size_t(c->second)])
      return fail(cmd + " takes " + std::to_string(names.argc[size_t(c->second)]) + " arguments, got " +
                  std::to_string(args.size()));
    std::vector<uint16_t>& w = out->back().words;
    w.push_back(uint16_t(c->second));
    for (const std::string& a : args) {
      if (a.empty()) return fail("an empty argument");
      if (a[0] == '@') {
        auto p = program.find(a.substr(1));
        if (p == program.end()) return fail("unknown program " + a);
        w.push_back(uint16_t(p->second));
      } else if (a[0] == ']') {
        w.push_back(uint16_t(0xC000 | (std::strtol(a.c_str() + 1, nullptr, 2) & 0xFF)));
      } else if (std::isdigit(static_cast<unsigned char>(a[0])) || a[0] == '-') {
        const long v = std::strtol(a.c_str(), nullptr, 10);
        if (v < -8192 || v > 8191) return fail("number out of range: " + a);
        w.push_back(uint16_t(v & 0x3FFF));
      } else if (a.size() == 1 && a[0] >= 'A' && a[0] <= 'Z') {
        w.push_back(uint16_t(0x4000 | (a[0] - 'A')));
      } else if (auto v = variable.find(a); v != variable.end()) {
        w.push_back(uint16_t(0x8000 | v->second));
      } else {
        return fail("unknown variable " + a);
      }
    }
  }
  return true;
}

}  // namespace kml
