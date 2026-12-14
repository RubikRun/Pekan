#pragma once

#include <string>

namespace Pekan
{
namespace FileUtils
{

	// Reads a text file's content into a string.
	// Returns true if the file was read successfully.
	bool readTextFileToString(const char* filepath, std::string& content);

	// Writes a string into a text file.
	// If the file doesn't exist, it will be created.
	// If the file exists, it will be overwritten.
	// Returns true if the file was written and closed successfully.
	bool writeStringToTextFile(const char* filepath, const char* content);

	// Writes a string into a text file using a temporary staging file.
	// If the file doesn't exist, it will be created.
	// If the file exists, it will be replaced after a successful write and close of the temporary file.
	// Returns true if the file was replaced / written and closed successfully..
	bool writeStringToTextFileAtomically(const char* filepath, const char* content);

	// Reads an image file.
	// Returns raw pixel data, where each byte is a component of a pixel.
	// 
	// Fills in output parameters with
	// - width of image, in pixels
	// - height of image, in pixels
	// - number of color channels of the image
	// 
	// If image fails to load, a null pointer will be returned.
	const unsigned char* readImageFile(const char* filepath, int& width, int& height, int& numChannels);

} // namespace FileUtils
} // namespace Pekan
