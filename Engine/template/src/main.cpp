#include "app_template_file.h"

int main(int argc, char **argv) {
  AppTemplateName app;
  return strafe::run(argc, argv, app, {.title = "AppTemplateName"});
}
