#include "FileUtils.h"
#include "PekanLogger.h"

#include <stb/stb_image.h>

#include <filesystem>
#include <fstream>
#include <sstream>

namespace Pekan
{
namespace FileUtils
{

	bool readTextFileToString(const char* filepath, std::string& content)
	{
		std::ifstream file(filepath);
		if (!file.is_open()) {
			PK_LOG_ERROR("Failed to open file for reading: " << filepath, "Pekan");
			return false;
		}

		std::ostringstream buffer;
		buffer << file.rdbuf();

		file.close();
		if (file.is_open())
		{
			PK_LOG_ERROR("Failed to close file: " << filepath, "Pekan");
		}

		content = buffer.str();
		return true;
	}

	bool writeStringToTextFile(const char* filepath, const char* content)
	{
		std::ofstream file(filepath);
		if (!file.is_open())
		{
			PK_LOG_ERROR("Failed to write file: " << filepath, "Pekan");
			return false;
		}

		file << content;
		if (!file)
		{
			PK_LOG_ERROR("Failed to write file: " << filepath, "Pekan");
			return false;
		}

		file.close();
		if (!file)
		{
			PK_LOG_ERROR("Failed to close file: " << filepath, "Pekan");
			return false;
		}

		return true;
	}

	bool writeStringToTextFileAtomically(const char* filepath, const char* content)
	{
		// The given filepath might be relative, so resolve it to an absolute path.
		std::error_code error;
		const std::filesystem::path destinationFilepath = std::filesystem::absolute(filepath, error);
		if (error)
		{
			PK_LOG_ERROR("Failed to resolve filepath " << filepath << ": " << error.message(), "Pekan");
			return false;
		}

		// Append ".tmp" to get a temporary filepath beside the requested filepath.
		const std::filesystem::path temporaryFilepath = destinationFilepath.string() + ".tmp";

		// Write the content to the temporary file, overwriting any leftover content.
		if (!writeStringToTextFile(temporaryFilepath.string().c_str(), content))
		{
			std::filesystem::remove(temporaryFilepath, error);
			return false;
		}

		// Replace the destination file only after the temporary file was written and closed successfully.
		std::filesystem::rename(temporaryFilepath, destinationFilepath, error);
		if (error)
		{
			PK_LOG_ERROR("Failed to replace file " << filepath << ": " << error.message(), "Pekan");
			std::filesystem::remove(temporaryFilepath, error);
			return false;
		}

		return true;
	}

	const unsigned char* readImageFile(const char* filepath, int& width, int& height, int& numChannels)
	{
		stbi_set_flip_vertically_on_load(true);
		return stbi_load(filepath, &width, &height, &numChannels, 0);
	}

} // namespace FileUtils
} // namespace Pekan
