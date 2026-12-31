#include "Interface/object.hpp"


int object::get_property_int(const std::string& key)
{
    // Возвращаем номер свойства в списке
    return std::stoi(get_property_string(key).c_str());
}

float object::get_property_float(const std::string& key)
{
    return static_cast<float>(std::strtod(get_property_string(key).c_str(), nullptr));
}

std::string object::get_property_string(const std::string& key)
{
    // Получаем имя в виде строки
    return properties.at(key);
}
