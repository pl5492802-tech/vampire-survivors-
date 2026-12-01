cmake_minimum_required(VERSION 3.20)
project(survivors360 C)

add_executable(default main.c rede.c)
xsdk_add_xex(default TITLE_ID 0x53555256 NAME "Survivors 360")
