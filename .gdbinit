# allocator helpers and commands
set environment DEBUG_MALLOC=2
# b malloc.c:198

define walk
  set $h = head_list
  set $i = 0
  while $h != 0 && $i < 64
    printf "Header %p user_addr=%p size=%zu free=%d next=%p\n", $h, $h->user_addr, $h->size, $h->free, $h->next
    set $h = $h->next
    set $i = $i + 1
  end
  if $i == 64
    echo "possible cycle\n"
  end
end
