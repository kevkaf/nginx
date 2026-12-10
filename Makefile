TARGET	:= bin/nginx

SRC_DIR	:= src
INC_DIR	:= include
BUILD_DIR	:= build
OBJ_DIR	:= $(BUILD_DIR)/obj


CC	:= gcc
CFLAGS	:=	-g -Wall -Wextra -Werror -pedantic -I$(INC_DIR)
DFLAGS	:= -MMD -MP


SRCS	:= $(wildcard $(SRC_DIR)/*.c)
OBJS	:= $(patsubst $(SRC_DIR)/%.c, $(OBJ_DIR)/%.o, $(SRCS))
DEPS	:= $(OBJS:.o=.d)


.PHONY: all clean fclean re

all: $(TARGET)


$(TARGET): $(OBJS)
	@mkdir -p $(dir $@)
	$(CC) $^ -o $@
	@echo "Built successfully: $@"


$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DFLAGS) -c $< -o $@
	@echo "Compiled: $<"

clean:
	@rm -rf $(BUILD_DIR)
	@echo "Removed build artifacts"

fclean: clean
	@rm -rf $(dir $(TARGET))
	@echo "Removed compiled binaries"

re: fclean all

-include $(DEPS)
