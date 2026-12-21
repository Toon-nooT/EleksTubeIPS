/*
 * Button.h
 *
 *  Created on: Apr 15, 2018
 *      Author: mpand
 */

#ifndef LIBRARIES_NIXIEMISC_BUTTON_H_
#define LIBRARIES_NIXIEMISC_BUTTON_H_

#include <Arduino.h>

class Button {
public:
	// hold only comes with setHoldTime(), see there
	enum Event {none, button_clicked, long_press, hold};

	Button() {
	}

	bool state();
	Event getEvent();
	// 0, the default: long_press comes as soon as the button has been down for 500 ms. Otherwise
	// a hold ladder: long_press when it's let go after 500 ms but before holdMs, and hold once it
	// has been down for holdMs. long_press then comes at release, so it can't also start a hold.
	void setHoldTime(unsigned long holdMs) { this->holdMs = holdMs; }
	void setCallback(std::function<void(const Button*, Event)> callback);

protected:
	virtual byte getPinValue() = 0;
	void dispatchEvent(Event);

	unsigned long closedTime = 0;
	unsigned long clickTime = 0;
	bool wasPressed = false;
	bool wasLongPress = false;
	unsigned long holdMs = 0;

	std::function<void(const Button*, Event)> callback;
};

#endif /* LIBRARIES_NIXIEMISC_BUTTON_H_ */
