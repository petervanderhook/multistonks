#include "saved-world-calendar.hpp"
#include <iostream>

using stonks::worldprocess::PersonalSaveWithinWorld;
// The real maintenance cut: a selected March 29 character, April 11 world,
// and a newer April 25 personal autosave which must not be imported instead.
static_assert(PersonalSaveWithinWorld(L"1986/03/29",L"1986/04/11"));
static_assert(PersonalSaveWithinWorld(L"1986/04/11",L"1986/04/11"));
static_assert(!PersonalSaveWithinWorld(L"1986/04/25",L"1986/04/11"));
static_assert(PersonalSaveWithinWorld(L"1985/12/31",L"1986/01/01"));
static_assert(PersonalSaveWithinWorld(L"2000/02/29",L"2000/03/01"));
static_assert(!PersonalSaveWithinWorld(L"1900/02/29",L"1900/03/01"));
static_assert(!PersonalSaveWithinWorld(L"1986/04/31",L"1986/05/01"));
static_assert(!PersonalSaveWithinWorld(L"1986/00/01",L"1986/01/01"));
static_assert(!PersonalSaveWithinWorld(L"0000/01/01",L"1986/01/01"));
static_assert(!PersonalSaveWithinWorld(L"1986/3/29",L"1986/04/11"));
static_assert(!PersonalSaveWithinWorld(L"1986/03/29",L"1986/04/00"));
static_assert(!PersonalSaveWithinWorld(L"1986/03/29extra",L"1986/04/11"));
int main(){std::cout<<"PASS saved-world calendar: older personal catch-up, equal cut, ahead denied, Gregorian and malformed dates\n";}
