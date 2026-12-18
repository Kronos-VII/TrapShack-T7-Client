#pragma once

#include <std_include.hpp>

class html_argument final {
public:
  html_argument() = default;
  html_argument(VARIANT *val);
  html_argument(CComVariant val);

  bool is_empty() const;

  bool is_string() const;
  bool is_number() const;
  bool is_bool() const;

  std::string get_string() const;
  int get_number() const;
  bool get_bool() const;

  inline const CComVariant &get() const { return this->value_; }

  void copy_to(VARIANT &var) const;
  void move_to(VARIANT *var);

private:
  CComVariant value_{};
};

// Text for the page. Ours is UTF-8, paths from Windows may still be in the
// system's own code page.
CComVariant page_text(const std::string &text);
