#pragma once

#include "Widget.h"

#include <string>

namespace Pekan
{
namespace GUI
{

	// A widget allowing user to enter and edit a single line of text in GUI.
	//
	// NOTE: Instances of this class MUST be owned by an InputTextWidget_Ptr
	class InputTextWidget : public Widget
	{
	public: /* functions */

		void create(GUIWindow* guiWindow);
		void create(GUIWindow* guiWindow, const char* label);
		void create(GUIWindow* guiWindow, const char* label, const std::string& initialValue);
		void destroy();

		const std::string& getValue() const;

		// Returns true if the value of this widget has been changed by user in GUI
		// since last call to getValue().
		bool wasChangedByUserSinceLastAccess() const;

		const std::string& getLabel() const;

	private: /* functions */

		void _render() const override;

	private: /* variables */

		// Label to be displayed next to the widget
		std::string m_label;

		// Text entered in the widget
		mutable std::string m_value;

		// A flag indicating if the value of this widget has been changed by user in GUI
		// since last call to getValue().
		mutable bool m_valueChangedByUserSinceLastAccess = false;
	};

	typedef std::shared_ptr<InputTextWidget> InputTextWidget_Ptr;
	typedef std::shared_ptr<const InputTextWidget> InputTextWidget_ConstPtr;

} // namespace GUI
} // namespace Pekan
