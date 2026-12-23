#pragma once

#include <string>

namespace caligo {

class Document;

bool WriteProjectFile(const Document& doc, const std::string& path);
bool ReadProjectFile(Document& doc, const std::string& path);
bool ExportOBJFile(const Document& doc, const std::string& path);
bool ExportSTLFile(const Document& doc, const std::string& path);
bool ExportGLBFile(const Document& doc, const std::string& path);
bool ImportOBJFile(Document& doc, const std::string& path);
bool ImportSTLFile(Document& doc, const std::string& path);
bool ImportGLBFile(Document& doc, const std::string& path);
bool ImportGLTFFile(Document& doc, const std::string& path);

}  // namespace caligo
