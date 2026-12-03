#pragma once

#include <boost/json.hpp>
#include <string>
#include <vector>

namespace SettingsDictionary
{
boost::json::object HandleRequest(const boost::json::object &request);
struct QuickWubiPreview
{
    std::string word;
    std::string code;
    bool exists = false;
    std::vector<std::string> collisions;
};
bool PreviewQuickWubiWord(const std::string &word, QuickWubiPreview &preview, std::string &error);
std::string AddQuickWubiWord(const QuickWubiPreview &preview);
}
