def configure(env):
    drivers = ("d3d3_software", "d3d7", "d3d9", "opengl1")
    env["fixed_function"] = env.get("platform") != "server" and any(env.get(driver, False) for driver in drivers)
    if not env["fixed_function"]:
        return
    env.AppendUnique(CPPDEFINES=["FIXED_FUNCTION_ENABLED"])
    for driver in drivers:
        if env.get(driver, False):
            env.AppendUnique(CPPDEFINES=[driver.upper() + "_ENABLED"])
