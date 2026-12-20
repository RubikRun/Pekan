#include "InputTextWidget.h"

#include "PekanLogger.h"

#include "imgui.h"

namespace Pekan
{
namespace GUI
{

	void InputTextWidget::create(GUIWindow* guiWindow)
	{
		Widget::create(guiWindow);
	}
	void InputTextWidget::create(GUIWindow* guiWindow, const char* label)
	{
		Widget::create(guiWindow);
		m_label = label;
	}
	void InputTextWidget::create(GUIWindow* guiWindow, const char* label, const std::string& initialValue)
	{
		Widget::create(guiWindow);
		m_label = label;
		m_value = initialValue;
	}
	void InputTextWidget::destroy()
	{
		m_label.clear();
		m_value.clear();
		m_valueChangedByUserSinceLastAccess = false;
		Widget::destroy();
	}

	const std::string& InputTextWidget::getValue() const
	{
		PK_ASSERT_QUICK(isValid());
		m_valueChangedByUserSinceLastAccess = false;
		return m_value;
	}

	const std::string& InputTextWidget::getLabel() const
	{
		PK_ASSERT_QUICK(isValid());
		return m_label;
	}

	void InputTextWidget::_render() const
	{
		PK_ASSERT_QUICK(isValid());

		// A callback that resizes the string.
		// It's called whenever the length of the text changes in GUI.
		// ImGui calls this before copying the edited text into our string's buffer.
		const auto resizeCallback = [](ImGuiInputTextCallbackData* data)
		{
			// Get a pointer to our string.
			// This is just a pointer to m_value but we use UserData to access it
			// because the resizeCallback lambda has to be captureless.
			std::string* value = static_cast<std::string*>(data->UserData);
			// Resize the string to fit the edited text.
			value->resize(data->BufTextLen);
			// Set ImGui's buffer pointer to our string's current buffer,
			// because when we resized the string it might have reallocated its buffer.
			data->Buf = value->data();

			return 0;
		};

		// Render the text input using the character buffer of m_value.
		if (ImGui::InputText
		(
			m_label.c_str(),                      // Label to display next to the widget.
			m_value.data(),                       // Buffer to write the edited text into.
			m_value.capacity() + 1,               // Size of our string's buffer, including the terminating null character.
			ImGuiInputTextFlags_CallbackResize,   // Tells ImGui to call resizeCallback before writing edited text.
			resizeCallback,                       // Callback that resizes the string.
			&m_value                              // Pointer to the string, passed to resizeCallback as UserData.
		))
		{
			m_valueChangedByUserSinceLastAccess = true;
		}
	}

	bool InputTextWidget::wasChangedByUserSinceLastAccess() const
	{
		return m_valueChangedByUserSinceLastAccess;
	}

} // namespace GUI
} // namespace Pekan
