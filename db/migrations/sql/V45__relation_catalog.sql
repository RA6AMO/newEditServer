CREATE OR REPLACE FUNCTION public.relation_catalog() RETURNS jsonb LANGUAGE sql STABLE AS $$
 SELECT jsonb_build_object(
  'items',ARRAY(SELECT jsonb_build_object(
                    'key',i.key,'name',i.name,
                    'global_id',r.global_id,'category',i.category)
                FROM stock_items i LEFT JOIN global_object_registry r
                ON i.key = r.object_type || '_catalog:' || r.object_id
                WHERE split_part(i.key,':',1) <> 'fixture'
                ORDER BY i.category,i.name,i.key),
  'interfaces',ARRAY(SELECT jsonb_build_object(
                       'id',id,'name',name,'description',description)
                     FROM interface_catalog
                     WHERE NOT is_deleted
                     ORDER BY name,id),
  'bindings',ARRAY(SELECT jsonb_build_object(
                     'owner_global_id',owner_global_id,'interface_id',interface_id,
                     'role',role,'is_primary',is_primary,'notes',notes)
                   FROM object_interface_binding
                   WHERE NOT is_deleted
                   ORDER BY owner_global_id,interface_id,role,is_primary,notes),
  'pairs',ARRAY(SELECT jsonb_build_object(
                  'tool_global_id',tool_global_id,'insert_global_id',insert_global_id,
                  'insert_role',insert_role,'seat_code',seat_code,
                  'positions_count',positions_count,'is_preferred',is_preferred,'notes',notes)
                FROM tool_insert_compatibility_catalog
                WHERE NOT is_deleted
                ORDER BY tool_global_id,insert_global_id,insert_role,seat_code,positions_count,is_preferred,notes)
 )
$$;
