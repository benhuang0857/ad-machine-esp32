/*
 * Network Tools Header
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Show network interface configuration
 *
 * @param argc Argument count
 * @param argv Argument values
 * @return 0 on success
 */
int comp_ifconfig_func(int argc, char **argv);

#ifdef __cplusplus
}
#endif
